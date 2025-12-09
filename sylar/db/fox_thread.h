#pragma once 

#include <thread>
#include <vector>
#include <list>
#include <map>
#include <event2/bufferevent.h>
#include <event2/buffer.h>
#include <event2/listener.h>

#include "sylar/singleton.h"
#include "sylar/mutex.h"

class FoxThread;
class IFoxThread {
public:
    typedef std::shared_ptr<IFoxThread> ptr;
    typedef std::function<void()> callback;

    virtual ~IFoxThread(){};
    // 分发任务
    virtual bool dispatch(callback cb) = 0;
    virtual bool dispatch(uint32_t id, callback cb) = 0;
    virtual bool batchDispatch(const std::vector<callback>& cbs) = 0;
    virtual void broadcast(callback cb) = 0;

    virtual void start() = 0;
    virtual void stop() = 0;
    virtual void join() = 0;
    virtual void dump(std::ostream& os) = 0;
    virtual uint64_t getTotal() = 0;
};

class FoxThread : public IFoxThread{
public:
    typedef std::shared_ptr<FoxThread> ptr;
    typedef IFoxThread::callback callback;
    typedef std::function<void (FoxThread*)> init_cb;

    // 初始化 libevent base 和 socketpair 通知管道
    FoxThread(const std::string& name = "", struct event_base* base = NULL);
    ~FoxThread();

    static FoxThread* GetThis();
    static const std::string& GetFoxThreadName();
    // 名称映射
    static void GetAllFoxThreadName(std::map<uint64_t, std::string>& names);

    // 设置当前线程为 FoxThread 上下文
    void setThis();
    // 清除当前线程上下文
    void unsetThis();

    // 启动线程事件循环
    void start();

    // 将一个回调函数分发到该线程执行
    virtual bool dispatch(callback cb);
    virtual bool dispatch(uint32_t id, callback cb);
    virtual bool batchDispatch(const std::vector<callback>& cbs);
    virtual void broadcast(callback cb);

    void join();
    void stop();
    bool isStart() const { return m_start;}

    struct event_base* getBase() { return m_base;}
    std::thread::id getId() const;

    // 局部数据存储
    void* getData(const std::string& name);
    template<class T>
    T* getData(const std::string& name) {
        return (T*)getData(name);
    }
    void setData(const std::string& name, void* v);

    // 设置初始化回调 (线程启动时执行)
    void setInitCb(init_cb v) { m_initCb = v;}

    void dump(std::ostream& os);
    virtual uint64_t getTotal() { return m_total;}
private:
    // 线程内循环函数
    void thread_cb();
    // Libevent 的读事件回调：当 dispatch() 写入数据到管道时触发
    static void read_cb(evutil_socket_t sock, short which, void* args);

private:
    evutil_socket_t m_read;  // 管道读端 (绑定到 libevent)
    evutil_socket_t m_write; // 管道写端 (外部调用 dispatch 时写入)
    struct event_base* m_base; // Libevent 核心结构
    struct event* m_event;     // 管道读事件
    std::thread* m_thread;     // 实际的线程对象
    RWMutex m_mutex;
    std::list<callback> m_callbacks; // 任务队列

    std::string m_name;
    init_cb m_initCb;

    std::map<std::string, void*> m_datas;   // 数据存储

    bool m_working;
    bool m_start;
    uint64_t m_total;   // 任务总数
};

class FoxThreadPool : public IFoxThread{
public:
    typedef std::shared_ptr<FoxThreadPool> ptr;
    typedef IFoxThread::callback callback;

    FoxThreadPool(uint32_t size, const std::string& name = "", bool advance = false);
    ~FoxThreadPool();

    void start();
    void stop();
    void join();

    // 随机线程执行
    bool dispatch(callback cb);
    bool batchDispatch(const std::vector<callback>& cb);
    // 指定线程执行
    bool dispatch(uint32_t id, callback cb);

    FoxThread* getRandFoxThread();
    void setInitCb(FoxThread::init_cb v) { m_initCb = v;}

    void dump(std::ostream& os);

    void broadcast(callback cb);
    virtual uint64_t getTotal() { return m_total;}
private:
    void releaseFoxThread(FoxThread* t);
    void check();

    void wrapcb(std::shared_ptr<FoxThread>, callback cb);
private:
    uint32_t m_size;
    uint32_t m_cur;
    std::string m_name;
    bool m_advance;  // 是否开启高级调度 (任务窃取等逻辑，默认 false)
    bool m_start;
    RWMutex m_mutex;
    std::list<callback> m_callbacks;
    std::vector<FoxThread*> m_threads;
    std::list<FoxThread*> m_freeFoxThreads;
    FoxThread::init_cb m_initCb;
    uint64_t m_total;
};

class FoxThreadManager {
public:
    typedef IFoxThread::callback callback;
    
    // 指定线程名并分发
    void dispatch(const std::string& name, callback cb);
    void dispatch(const std::string& name, uint32_t id, callback cb);
    void batchDispatch(const std::string& name, const std::vector<callback>& cbs);
    void broadcast(const std::string& name, callback cb);

    void dumpFoxThreadStatus(std::ostream& os);

    void init();
    void start();
    void stop();

    IFoxThread::ptr get(const std::string& name);
    void add(const std::string& name, IFoxThread::ptr thr);
private:
    std::map<std::string, IFoxThread::ptr> m_threads; // 线程池
};

typedef Singleton<FoxThreadManager> FoxThreadMgr;