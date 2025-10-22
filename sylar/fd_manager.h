#pragma once

#include <memory>
#include <vector>
#include "thread.h"
#include "singleton.h"


/*
    句柄fd上下文类
        设置fd属性
*/
class FdCtx: public std::enable_shared_from_this<FdCtx> {
public:
    typedef std::shared_ptr<FdCtx> ptr;

    // 通过文件句柄构造FdCtx
    FdCtx(int fd);

    // 析构
    ~FdCtx();

    // 是否初始化完成
    bool isInit() const {  return m_isInit;}

    // 是否socket
    bool isSocket() const {  return m_isSocket;}

    // 是否已关闭
    bool isClose() const {  return m_isClosed;}

    // 设置用户主动设置非阻塞
    void setUserNonblock(bool v) {  m_userNonblock = v;}

    // 获取是否用户主动设置的非阻塞
    bool getUserNonblock() const { return m_userNonblock;}

    // 设置系统非阻塞
    void setSysNonblock(bool v) { m_sysNonblock = v;}
    
    // 获取系统是否非阻塞
    bool getSysNonblock() const { return m_sysNonblock;}

    /**
     * @brief 设置超时时间
     * @param[in] type 类型SO_RCVTIMEO(读超时), SO_SNDTIMEO(写超时)
     * @param[in] v 时间毫秒
     */
    void setTimeout(int type, uint64_t v);

    /**
     * @brief 获取超时时间
     * @param[in] type 类型SO_RCVTIMEO(读超时), SO_SNDTIMEO(写超时)
     * @return 超时时间毫秒
     */
    uint64_t getTimeout(int type);

private:
    // 初始化
    bool init();

    /// 是否初始化
    bool m_isInit: 1;   // 1位
    /// 是否socket
    bool m_isSocket: 1;
    /// 是否hook非堵塞--系统内部判断超时机制需要非堵塞io，与用户设置分离
    bool m_sysNonblock: 1;
    /// 是否用户设置非堵塞
    bool m_userNonblock: 1;
    /// 是否关闭
    bool m_isClosed: 1;
    /// 文件fd
    int m_fd;
    /// 读超时时间毫秒
    uint64_t m_recvTimeout;
    /// 写超时时间毫秒
    uint64_t m_sendTimeout;
};

// 句柄管理类
class FdManager{
public:
    typedef RWMutex RWMutexType;

    // 无参构造
    FdManager();

    /**
     * @brief 获取/创建文件句柄类FdCtx
     * @param[in] fd 文件句柄
     * @param[in] auto_create 是否自动创建
     * @return 返回对应文件句柄类FdCtx::ptr
     */
    FdCtx::ptr get(int fd, bool auto_create = false);

    /**
     * @brief 删除文件句柄类
     * @param[in] fd 文件句柄
     */
    void del(int fd);

private:
    /// 读写锁
    RWMutexType m_mutex;
    /// 文件句柄集合
    std::vector<FdCtx::ptr> m_datas;
};

/// 句柄管理类单例
typedef Singleton<FdManager> FdMgr;