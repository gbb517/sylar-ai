#include "fd_manager.h"
#include "hook.h"
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <iostream>

// 通过文件句柄构造FdCtx
FdCtx::FdCtx(int fd)
    : m_isInit(false)
    , m_isSocket(false)
    , m_sysNonblock(false)
    , m_userNonblock(false)
    , m_isClosed(false)
    , m_fd(fd)
    , m_recvTimeout(-1)     // uint的-1-》max
    , m_sendTimeout(-1){
    init();
}

// 析构
FdCtx::~FdCtx(){
}

// 初始化
bool FdCtx::init(){
    if(m_isInit){
        return true;
    }
    m_recvTimeout = -1;
    m_sendTimeout = -1;

    // 文件的详细信息
    struct stat fd_stat;
    if(-1 == fstat(m_fd, &fd_stat)){
        // 无效fd
        m_isInit = false;
        m_isSocket = false;
    }else {
        m_isInit = true;
        m_isSocket = S_ISSOCK(fd_stat.st_mode);
    }

    if(m_isSocket){
        // hook 调用
        int flags = fcntl_f(m_fd, F_GETFL, 0);
        if(!(flags & O_NONBLOCK)){
            fcntl_f(m_fd, F_SETFL, flags | O_NONBLOCK);
        }
        m_sysNonblock = true;
    } else {
        m_sysNonblock = false;
    }

    m_userNonblock = false;
    m_isClosed = false;
    return m_isInit;
}


void FdCtx::setTimeout(int type, uint64_t v){
    if(type == SO_RCVTIMEO){
        m_recvTimeout = v;
    }else {
        m_sendTimeout = v;
    }
}

uint64_t FdCtx::getTimeout(int type){
    if(type == SO_RCVTIMEO){
        return m_recvTimeout;
    }else{
        return m_sendTimeout;
    }
}

FdManager::FdManager(){
    m_datas.resize(64);
}

FdCtx::ptr FdManager::get(int fd, bool auto_create){
    // auto_create若为 true，当 fd 不存在时自动创建上下文；若为 false，则仅查找不创建。
    if(fd == -1){
        return nullptr;
    }
    // std::cout << "get size: " << m_datas.size() << " fd: "<< fd << std::endl;
    RWMutexType::ReadLock lock(m_mutex);
    if((int)m_datas.size() <= fd) {
        if(auto_create == false) {
            return nullptr;
        }
    } else {
        if(m_datas[fd] || !auto_create) {
            return m_datas[fd];
        }
    }
    lock.unlock();

    // 创建
    RWMutexType::WriteLock lock2(m_mutex);
    FdCtx::ptr ctx(new FdCtx(fd));
    if(fd >= (int)m_datas.size()){
        // 扩容
        m_datas.resize(fd * 1.5);
    }
    
    m_datas[fd] = ctx;
    return ctx;
}

void FdManager::del(int fd){
    RWMutexType::WriteLock lock(m_mutex);
    if((int)m_datas.size() <= fd){
        return;
    }
    m_datas[fd].reset();
}