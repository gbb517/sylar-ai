#pragma once

#include <stdlib.h>
#include <hiredis-vip/hiredis.h>
#include <hiredis-vip/hircluster.h>
#include <hiredis-vip/adapters/libevent.h>
#include <sys/time.h>
#include <string>
#include <memory>
#include "sylar/db/fox_thread.h"
#include "sylar/mutex.h"
#include "sylar/singleton.h"
#include "sylar/scheduler.h"

typedef std::shared_ptr<redisReply> ReplyPtr;

// Redis 客户端方法
class IRedis{
public:
    enum Type{
        REDIS = 1,
        REDIS_CLUSTER = 2,
        FOX_REDIS = 3,         // 异步单机 (基于 FoxThread + Libevent)
        FOX_REDIS_CLUSTER = 4  // 异步集群
    };
    typedef std::shared_ptr<IRedis> ptr;

    IRedis() :m_logEnable(true) {}

    virtual ~IRedis() {}
    // 命令接口( cmd("SET %s %s", key, val)) )
    virtual ReplyPtr cmd(const char* fmt, ...) = 0;
    virtual ReplyPtr cmd(const char* fmt, va_list ap) = 0;
    // vector 传参 (二进制安全)
    virtual ReplyPtr cmd(const std::vector<std::string>& argv) = 0;

    const std::string& getName() const { return m_name;}
    void setName(const std::string& v) { m_name = v;}

    const std::string& getPasswd() const { return m_passwd;}
    void setPasswd(const std::string& v) { m_passwd = v;}

    Type getType() const { return m_type;}
protected:
    std::string m_name;     // 实例名称
    std::string m_passwd;   // 密码
    Type m_type;            // 类型
    bool m_logEnable;       // 是否记录日志
};

// 同步 Redis 接口
class ISyncRedis : public IRedis{
public:
    typedef std::shared_ptr<ISyncRedis> ptr;
    virtual ~ISyncRedis() {}

    // 重连、超时、Pipeline 接口
    virtual bool reconnect() = 0;
    virtual bool connect(const std::string& ip, int port, uint64_t ms = 0) = 0;
    virtual bool connect() = 0;
    virtual bool setTimeout(uint64_t ms) = 0;

    // Pipeline 支持 (appendCmd + getReply)：只发送不等待结果
    virtual int appendCmd(const char* fmt, ...) = 0;
    virtual int appendCmd(const char* fmt, va_list ap) = 0;
    virtual int appendCmd(const std::vector<std::string>& argv) = 0;

    virtual ReplyPtr getReply() = 0;

    uint64_t getLastActiveTime() const { return m_lastActiveTime;}
    void setLastActiveTime(uint64_t v) { m_lastActiveTime = v;}

protected:
    uint64_t m_lastActiveTime;
};

// 同步单机 Redis 实现
class Redis : public ISyncRedis{
public:
    typedef std::shared_ptr<Redis> ptr;

    Redis();
    Redis(const std::map<std::string, std::string>& conf);

    // 连接实现
    virtual bool reconnect();
    virtual bool connect(const std::string& ip, int port, uint64_t ms = 0);
    virtual bool connect();
    virtual bool setTimeout(uint64_t ms);

    // 命令实现
    virtual ReplyPtr cmd(const char* fmt, ...);
    virtual ReplyPtr cmd(const char* fmt, va_list ap);
    virtual ReplyPtr cmd(const std::vector<std::string>& argv);

    virtual int appendCmd(const char* fmt, ...);
    virtual int appendCmd(const char* fmt, va_list ap);
    virtual int appendCmd(const std::vector<std::string>& argv);

    virtual ReplyPtr getReply();
private:
    std::string m_host;
    uint32_t m_port;
    uint32_t m_connectMs;
    struct timeval m_cmdTimeout;
    /// hiredis 的上下文
    std::shared_ptr<redisContext> m_context;
};

// 集群版本接口
class RedisCluster : public ISyncRedis {
public:
    typedef std::shared_ptr<RedisCluster> ptr;

    RedisCluster();
    RedisCluster(const std::map<std::string, std::string>& conf);

    // 连接实现
    virtual bool reconnect();
    virtual bool connect(const std::string& ip, int port, uint64_t ms = 0);
    virtual bool connect();
    virtual bool setTimeout(uint64_t ms);

    virtual ReplyPtr cmd(const char* fmt, ...);
    virtual ReplyPtr cmd(const char* fmt, va_list ap);
    virtual ReplyPtr cmd(const std::vector<std::string>& argv);

    virtual int appendCmd(const char* fmt, ...);
    virtual int appendCmd(const char* fmt, va_list ap);
    virtual int appendCmd(const std::vector<std::string>& argv);

    virtual ReplyPtr getReply();
private:
    std::string m_host;
    uint32_t m_port;
    uint32_t m_connectMs;
    struct timeval m_cmdTimeout;
    std::shared_ptr<redisClusterContext> m_context;
};

// 异步单机 Redis 实现
class FoxRedis : public IRedis{
public:
    typedef std::shared_ptr<FoxRedis> ptr;
    enum STATUS {
        UNCONNECTED = 0,
        CONNECTING = 1,
        CONNECTED = 2
    };
    enum RESULT {
        OK = 0,
        TIME_OUT = 1,
        CONNECT_ERR = 2,
        CMD_ERR = 3,
        REPLY_NULL = 4,
        REPLY_ERR = 5,
        INIT_ERR = 6
    };

    FoxRedis(FoxThread* thr, const std::map<std::string, std::string>& conf);
    ~FoxRedis();

    virtual ReplyPtr cmd(const char* fmt, ...);
    virtual ReplyPtr cmd(const char* fmt, va_list ap);
    virtual ReplyPtr cmd(const std::vector<std::string>& argv);

    bool init();
    int getCtxCount() const { return m_ctxCount;}
private:
    // 异步回调函数
    static void OnAuthCb(redisAsyncContext* c, void* rp, void* priv);
private:
    // 协程上下文：用于保存调用 cmd() 时的现场
    struct FCtx {
        std::string cmd;
        Scheduler* scheduler; // 调用者的协程调度器
        Fiber::ptr fiber;     // 调用者的协程
        ReplyPtr rpy;                // 结果回填
    };

    // 内部命令上下文：用于传给 libevent 回调
    struct Ctx{
        typedef std::shared_ptr<Ctx> ptr;

        event* ev;      // 超时定时器事件
        bool timeout;   // 是否超时
        FoxRedis* rds;  // 所属的 FoxRedis 对象
        std::string cmd;
        FCtx* fctx;     // 关联的协程上下文
        FoxThread* thread; // 所属的线程

        Ctx(FoxRedis* rds);
        ~Ctx();
        bool init();
        void cancelEvent();
        // 超时回调
        static void EventCb(int fd, short event, void* d);
    };

private:
    // 执行命令, 运行在 FoxThread 线程中
    virtual void pcmd(FCtx* ctx);
    // 执行初始化的函数，运行在 FoxThread 线程中
    bool pinit();
    void delayDelete(redisAsyncContext* c);
private:
    // 连接建立回调
    static void ConnectCb(const redisAsyncContext* c, int status);
    // 连接断开回调
    static void DisconnectCb(const redisAsyncContext* c, int status);
    // 命令执行结果回调 (核心：数据回来时触发)
    static void CmdCb(redisAsyncContext *c, void *r, void *privdata);
    // 定时 Ping 保活
    static void TimeCb(int fd, short event, void* d);
private:
    FoxThread* m_thread; // 绑定的 IO 线程
    std::shared_ptr<redisAsyncContext> m_context; // 异步上下文
    std::string m_host;
    uint16_t m_port;
    STATUS m_status;
    int m_ctxCount;

    struct timeval m_cmdTimeout;
    std::string m_err;
    struct event* m_event; // 定时器事件
};

// 异步集群 Redis 实现
class FoxRedisCluster : public IRedis{
public:
    typedef std::shared_ptr<FoxRedisCluster> ptr;
    enum STATUS {
        UNCONNECTED = 0,
        CONNECTING = 1,
        CONNECTED = 2
    };
    enum RESULT {
        OK = 0,
        TIME_OUT = 1,
        CONNECT_ERR = 2,
        CMD_ERR = 3,
        REPLY_NULL = 4,
        REPLY_ERR = 5,
        INIT_ERR = 6
    };

    FoxRedisCluster(FoxThread* thr, const std::map<std::string, std::string>& conf);
    ~FoxRedisCluster();

    virtual ReplyPtr cmd(const char* fmt, ...);
    virtual ReplyPtr cmd(const char* fmt, va_list ap);
    virtual ReplyPtr cmd(const std::vector<std::string>& argv);

    int getCtxCount() const { return m_ctxCount;}

    bool init();
private:
    struct FCtx {
        std::string cmd;
        Scheduler* scheduler;
        Fiber::ptr fiber;
        ReplyPtr rpy;
    };
    struct Ctx {
        typedef std::shared_ptr<Ctx> ptr;

        event* ev;
        bool timeout;
        FoxRedisCluster* rds;
        FCtx* fctx;
        std::string cmd;
        //std::vector<std::string> parts;
        FoxThread* thread;
        //int cancel_count;
        //int destory;
        //int callback_count;
        //sylar::RWMutex mutex;

        //Ctx::ptr ref;
        //Ctx::ptr tref;
        void cancelEvent();

        Ctx(FoxRedisCluster* rds);
        ~Ctx();
        bool init();
        static void EventCb(int fd, short event, void* d);
    };
private:
    virtual void pcmd(FCtx* ctx);
    bool pinit();
    void delayDelete(redisAsyncContext* c);
    static void OnAuthCb(redisClusterAsyncContext* c, void* rp, void* priv);
private:
    static void ConnectCb(const redisAsyncContext* c, int status);
    static void DisconnectCb(const redisAsyncContext* c, int status);
    static void CmdCb(redisClusterAsyncContext*c, void *r, void *privdata);
    static void TimeCb(int fd, short event, void* d);
private:
    FoxThread* m_thread;
    std::shared_ptr<redisClusterAsyncContext> m_context;
    std::string m_host;
    STATUS m_status;
    int m_ctxCount;

    struct timeval m_cmdTimeout;
    std::string m_err;
    struct event* m_event;
};

// Redis 连接池管理器
class RedisManager{
public:
    RedisManager();
    IRedis::ptr get(const std::string& name);

    std::ostream& dump(std::ostream& os);
private:
    // 连接归还策略
    void freeRedis(IRedis* r);
    void init();
private:
    RWMutex m_mutex;
    // 名字 -> 连接列表 (例如 "cache" -> [conn1, conn2])
    std::map<std::string, std::list<IRedis*> > m_datas;
    // 配置缓存
    std::map<std::string, std::map<std::string, std::string> > m_config;
};

typedef Singleton<RedisManager> RedisMgr;

// Redis 工具类
class RedisUtil {
public:
    // 直接执行命令：RedisUtil::Cmd("cache", "GET %s", "key")
    static ReplyPtr Cmd(const std::string& name, const char* fmt, ...);
    static ReplyPtr Cmd(const std::string& name, const char* fmt, va_list ap); 
    static ReplyPtr Cmd(const std::string& name, const std::vector<std::string>& args); 

    // 带重试机制的命令执行
    static ReplyPtr TryCmd(const std::string& name, uint32_t count, const char* fmt, ...);
    static ReplyPtr TryCmd(const std::string& name, uint32_t count, const std::vector<std::string>& args); 
};


