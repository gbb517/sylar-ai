#include <dlfcn.h>

#include "hook.h"
#include "config.h"
#include "log.h"
#include "fiber.h"
#include "iomanager.h"
#include "fd_manager.h"
#include "macro.h"

Logger::ptr g_logger = SYLAR_LOG_NAME("system");

static ConfigVar<int>::ptr g_tcp_connect_timeout = 
    Config::Lookup("tcp.connect.timeout", 5000, "tcp connect timeout");

// 线程独立
static thread_local bool t_hook_enable = false;

// 要用dlsym，通过宏简化编码
#define HOOK_FUN(XX)    \
    XX(sleep)           \
    XX(usleep) \
    XX(nanosleep) \
    XX(socket) \
    XX(connect) \
    XX(accept) \
    XX(read) \
    XX(readv) \
    XX(recv) \
    XX(recvfrom) \
    XX(recvmsg) \
    XX(write) \
    XX(writev) \
    XX(send) \
    XX(sendto) \
    XX(sendmsg) \
    XX(close) \
    XX(fcntl) \
    XX(ioctl) \
    XX(getsockopt) \
    XX(setsockopt)

void hook_init(){
    static bool is_inited = false;
    if(is_inited){
        return;
    }
// 将名为 name 的系统函数通过 dlsym 动态绑定到对应的函数指针变量 name_f
#define XX(name) name ## _f = (name ## _fun)dlsym(RTLD_NEXT, #name);
    HOOK_FUN(XX);
#undef XX
// sleep_f = (sleep_fun)dlsym(RTLD_NEXT, "sleep"); ...
}

static uint64_t s_connect_timeout = -1;
struct _HookIniter {
    _HookIniter(){
        // 先动态绑定
        hook_init();
        s_connect_timeout = g_tcp_connect_timeout->getValue();
        // 设置超时时间设置修改回调函数
        g_tcp_connect_timeout->addListener([](const int& old_value, const int& new_value){
            SYLAR_LOG_INFO(g_logger) << "tcp connect timeout changed from " 
                                     << old_value << " to " << new_value;
            s_connect_timeout = new_value;
        });
    }
};
static _HookIniter s_hook_initer;

bool is_hook_enable(){
    return t_hook_enable;
}

void set_hook_enable(bool flag){
    t_hook_enable = flag;
}

struct timer_info {
    int cancelled = 0;
};

template<typename OriginFun, typename... Args>
static ssize_t do_io(int fd, OriginFun fun, const char* hook_fun_name,
        uint32_t event, int timeout_so, Args&&... args){
    if(!t_hook_enable){
        // 不使用hook，使用原始系统函数，可变参数传入数据
        return fun(fd, std::forward<Args>(args)...);
    }

    // 获取fd上下文信息
    FdCtx::ptr ctx = FdMgr::GetInstance()->get(fd);
    if(!ctx){
        // 无上下文，直接调用
        return fun(fd, std::forward<Args>(args)...);
    }

    if(ctx->isClose()){
        errno = EBADF;  // 文件已关闭
        return -1;
    }

    if(!ctx->isSocket() || ctx->getUserNonblock()){
        // 非 socket 或用户强制非阻塞，直接调用
        return fun(fd, std::forward<Args>(args)...);
    }

    // 获取触发时间
    uint64_t to = ctx->getTimeout(timeout_so);
    std::shared_ptr<timer_info> tinfo(new timer_info);  // 用于取消定时器

// retry，根goto结合，在后续的规定时间里，有间隔的去尝试执行操作。
retry:
    // 调用原始函数并返回处理结果
    ssize_t n = fun(fd, std::forward<Args>(args)...);
    // 被信号中断（EINTR）
    while(n == -1 && errno == EINTR) {
        fun(fd, std::forward<Args>(args)...);   // 重试
    }
    // 数据未就绪（EAGAIN）​
    if(n == -1 && errno == EAGAIN){
        // 1. 注册定时器（超时回调）
        IOManager* iom = IOManager::GetThis();
        Timer::ptr timer;
        std::weak_ptr<timer_info> winfo(tinfo);
        // 需要加入 to != 0
        if(to != (uint64_t)-1){ // 如果设置了超时——超时后取消事件
            timer = iom->addConditionTimer(to, [winfo, fd, iom, event](){
                auto t = winfo.lock();
                if(!t || t->cancelled){
                    return;
                }
                // 超时触发设置
                t->cancelled = ETIMEDOUT;
                iom->cancelEvent(fd, (IOManager::Event)(event));    // 需要做的事件
            }, winfo);
        }

        // 2. 注册事件监听（如可读/可写）
        int rt = iom->addEvent(fd, (IOManager::Event)(event));  // 事件触发会返回
        if(SYLAR_UNLIKELY(rt)){ // 注册监听失败
            SYLAR_LOG_ERROR(g_logger) << hook_fun_name << " addEvent("
                << fd << ", " << event << ")";
            if(timer){
                timer->cancel();
            }
            return -1;
        }else{
            // 3. 挂起当前协程（当前协程正在堵塞，给其他协程使用），等待事件触发或超时
            // 当 socket 可读/可写时，I/O 管理器（IOManager）会唤醒协程恢复到此处。
            Fiber::GetThis()->yield();
            // std::cout << fd << ": resume" << std::endl;
            // 4. 恢复执行后（触发）清理定时器
            if(timer){
                timer->cancel();
            }
            if(tinfo->cancelled){
                errno = tinfo->cancelled;
                return -1;
            }
            goto retry;   // 重新尝试 I/O
        }
    }
    return n;
}

extern "C"{
#define XX(name) name ## _fun name ## _f = nullptr;
    HOOK_FUN(XX);
#undef XX
// sleep_fun sleep_f = nullptr; 初始化

unsigned int sleep(unsigned int seconds){
    if(!t_hook_enable){
        // 使用原始系统函数
        return sleep_f(seconds);
    }
    // 获取自己的指针
    Fiber::ptr fiber = Fiber::GetThis();
    IOManager* iom = IOManager::GetThis();  // 调度器
    // 加入定时器事件
    iom->addTimer(seconds * 1000, std::bind((void(Scheduler::*)  
            (Fiber::ptr, int thread))&IOManager::schedule   // 成员函数指针
            , iom, fiber, -1));                             // 绑定的对象实例 参数
    // 进入sleep，让出协程
    Fiber::GetThis()->yield();
    return 0;
}

int usleep(useconds_t usec){
    if(!t_hook_enable){
        return usleep_f(usec);
    }
    Fiber::ptr fiber = Fiber::GetThis();
    IOManager* iom = IOManager::GetThis();  // 调度器
    iom->addTimer(usec / 1000, std::bind((void(Scheduler::*)  
            (Fiber::ptr, int thread))&IOManager::schedule   // 成员函数指针
            , iom, fiber, -1));                             // 绑定的对象实例 参数
    Fiber::GetThis()->yield();
    return 0;
}

int nanosleep(const struct timespec *req, struct timespec *rem){
    if(!t_hook_enable){
        return nanosleep_f(req, rem);
    }

    int timeout_ms = req->tv_sec * 1000 + req->tv_nsec / 1000 / 1000;
    Fiber::ptr fiber = Fiber::GetThis();
    IOManager* iom = IOManager::GetThis();
    iom->addTimer(timeout_ms, std::bind((void(Scheduler::*)  
            (Fiber::ptr, int thread))&IOManager::schedule   // 成员函数指针
            , iom, fiber, -1));                             // 绑定的对象实例 参数
    Fiber::GetThis()->yield();
    return 0;
}

int socket(int domain, int type, int protocol){
    if(!t_hook_enable){
        return socket_f(domain, type, protocol);
    }
    int fd = socket_f(domain, type, protocol);
    if(fd == -1){
        // 报错
        return fd;
    }
    // 加入fdManger
    FdMgr::GetInstance()->get(fd, true);
    return fd;
}

int connect_with_timeout(int fd, const struct sockaddr* addr, socklen_t addrlen, uint64_t timeout_ms){
    if(!t_hook_enable){
        return connect_f(fd, addr, addrlen);
    }
    // 获取fd上下文
    FdCtx::ptr ctx = FdMgr::GetInstance()->get(fd);
    if(!ctx || ctx->isClose()){
        errno = EBADE;  // 文件描述符无效或已关闭
        return -1;
    }
    if(!ctx->isSocket()){
        // 不是socket
        return connect_f(fd, addr, addrlen);
    }

    if(ctx->getUserNonblock()) {
        // 用户设置不堵塞
        return connect_f(fd, addr, addrlen);
    }

    // 0 成功 -1 失败
    int n = connect_f(fd, addr, addrlen);
    if(n == 0){
        return 0; // 连接立即成功
    }else if(n != -1 || errno != EINPROGRESS){
        // ​​EINPROGRESS​​：非阻塞模式下，连接未立即完成，需等待可写事件    
        // 其他error
        return n;
    }

    // 正在进行中连接...
    // 设置超时定时器​
    IOManager* iom = IOManager::GetThis();
    Timer::ptr timer;
    // 条件对象
    std::shared_ptr<timer_info> tinfo(new timer_info);
    std::weak_ptr<timer_info> winfo(tinfo);

    if(timeout_ms != (uint64_t)-1){
        // 有设置超时时间
        // 时间满足并且满足winfo条件，调用cb
        timer = iom->addConditionTimer(timeout_ms, [winfo, fd, iom](){
            auto t = winfo.lock();
            // 检查任务是否已被取消——未超时就完成
            if(!t || t->cancelled){
                return;
            }
            // 设置超时标志
            t->cancelled = ETIMEDOUT;
            iom->cancelEvent(fd, IOManager::WRITE);
        }, winfo);
    }
    // 注册可写事件监听​
    int rt = iom->addEvent(fd, IOManager::WRITE);
    if(rt == 0){
        Fiber::GetThis()->yield();      // 挂起当前协程，等待事件触发
        // 当 socket 可写时，协程被唤醒，继续执行后续逻辑
        if(timer){      
            // 若未超时，取消定时器
            timer->cancel();
        }
        if(tinfo->cancelled){       
            // 超时标志，说明已经触发一次操作，返回错误标志
            errno = tinfo->cancelled;
            return -1;
        }
    } else {
        if(timer){
            timer->cancel();
        }
        SYLAR_LOG_ERROR(g_logger) << "connect addEvent(" << fd << ", WRITE) error";
    }

    int error = 0;
    socklen_t len = sizeof(int);
    // 检查连接结果
    if(-1 == getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &len)){
        return -1;
    }
    if(!error) {
        return 0;
    } else {
        errno = error;
        return -1;
    }
}

int connect(int sockfd, const struct sockaddr *addr, socklen_t addrlen){
    return connect_with_timeout(sockfd, addr, addrlen, s_connect_timeout);
}

int accept(int s, struct sockaddr *addr, socklen_t *addrlen){
    int fd = do_io(s, accept_f, "accept", IOManager::READ, SO_RCVTIMEO, addr, addrlen);
    if(fd >= 0){
        FdMgr::GetInstance()->get(fd);
    }
    return fd;
}

ssize_t read(int fd, void *buf, size_t count){
    return do_io(fd, read_f, "read", IOManager::READ, SO_RCVTIMEO, buf, count);
}

ssize_t readv(int fd, const struct iovec *iov, int iovcnt){
    return do_io(fd, readv_f, "readv", IOManager::READ, SO_RCVTIMEO, iov, iovcnt);
}

ssize_t recv(int sockfd, void *buf, size_t len, int flags){
    return do_io(sockfd, recv_f, "recv", IOManager::READ, SO_RCVTIMEO, buf, len, flags);
}

ssize_t recvfrom(int sockfd, void *buf, size_t len, int flags, struct sockaddr *src_addr, socklen_t *addrlen){
    return do_io(sockfd, recvfrom_f, "recvfrom", IOManager::READ, SO_RCVTIMEO, buf, len, flags,
        src_addr, addrlen);
}

ssize_t recvmsg(int sockfd, struct msghdr *msg, int flags){
    return do_io(sockfd, recvmsg_f, "recvmsg", IOManager::READ, SO_RCVTIMEO, msg, flags);
}

ssize_t write(int fd, const void *buf, size_t count){
    return do_io(fd, write_f, "write", IOManager::WRITE, SO_SNDTIMEO, buf, count);
}

ssize_t writev(int fd, const struct iovec *iov, int iovcnt) {
    return do_io(fd, writev_f, "writev", IOManager::WRITE, SO_SNDTIMEO, iov, iovcnt);
}

ssize_t send(int s, const void *msg, size_t len, int flags){
    return do_io(s, send_f, "send", IOManager::WRITE, SO_SNDTIMEO, msg, len, flags);
}

ssize_t sendto(int s, const void *msg, size_t len, int flags, const struct sockaddr *to, socklen_t tolen) {
    return do_io(s, sendto_f, "sendto", IOManager::WRITE, SO_SNDTIMEO, msg, len, flags, to, tolen);
}

ssize_t sendmsg(int s, const struct msghdr *msg, int flags){
    return do_io(s, sendmsg_f, "sendmsg", IOManager::WRITE, SO_SNDTIMEO, msg, flags);
}

int close(int fd){
    if(!t_hook_enable){
        return close_f(fd);
    }

    FdCtx::ptr ctx = FdMgr::GetInstance()->get(fd);
    if(ctx){
        // 在管理类中删除，但fd本身没删除
        auto iom = IOManager::GetThis();
        if(iom){
            // 取消fd的相关事件
            iom->cancelAll(fd);
        }
        FdMgr::GetInstance()->del(fd);
    }
    return close_f(fd);
}

int fcntl(int fd, int cmd, .../* arg */){
    va_list va;
    va_start(va, cmd); 	// 初始化 va_list, 指向可变参数列表的第一个参数, cmd 为最后固定参数

    switch (cmd)
    {
    case F_SETFL:   // 设置文件描述符标志​
        {
            // 获取参数（如 O_NONBLOCK）
            int arg = va_arg(va, int);  // 从 va_list 中读取下一个参数，类型为 int，并移动指针到下一个参数
            va_end(va);                 // 清理 va_list，结束可变参数的读取。
            FdCtx::ptr ctx = FdMgr::GetInstance()->get(fd);
            if(!ctx || ctx->isClose() || !ctx->isSocket()){
                return fcntl_f(fd, cmd, arg);   // 非 socket 或无效 fd，直接透传
            }
            // 保存用户设置的非阻塞状态
            ctx->setUserNonblock(arg & O_NONBLOCK);
            if(ctx->getSysNonblock()){
                arg |= O_NONBLOCK;  // 系统层非阻塞，强制设置标志
            } else {
                arg &= ~O_NONBLOCK; // 系统层阻塞，强制清除标志
            }
            return fcntl_f(fd, cmd, arg);
        }
        break;
    case F_GETFL:   // 获取文件描述符标志​
        {
            va_end(va);
            int arg = fcntl_f(fd, cmd);     // 原始调用获取标志
            FdCtx::ptr ctx = FdMgr::GetInstance()->get(fd);
            if(!ctx || ctx->isClose() || !ctx->isSocket()){
                return arg;
            }
            // 返回的标志会反映 ​​用户层设置的非阻塞状态​​，而非实际系统状态
            if(ctx->getUserNonblock()){
                return arg | O_NONBLOCK;    
            }else{
                return arg & ~O_NONBLOCK;
            }
        }
        break;
    // 其他命令，透传
    case F_DUPFD:
    case F_DUPFD_CLOEXEC:
    case F_SETFD:
    case F_SETOWN:
    case F_SETSIG:
    case F_SETLEASE:
    case F_NOTIFY:
#ifdef F_SETPIPE_SZ
    case F_SETPIPE_SZ:
#endif
        {
            int arg = va_arg(va, int);
            va_end(va);
            return fcntl_f(fd, cmd, arg);
        }
        break;
    case F_GETFD:
    case F_GETOWN:
    case F_GETSIG:
    case F_GETLEASE:
#ifdef F_GETPIPE_SZ
    case F_GETPIPE_SZ:
#endif
        {
            va_end(va);
            return fcntl_f(fd, cmd);
        }
        break;
    case F_SETLK:
    case F_SETLKW:
    case F_GETLK:
        {
            struct flock* arg = va_arg(va, struct flock*);
            va_end(va);
            return fcntl_f(fd, cmd, arg);
        }
        break;
    case F_GETOWN_EX:
    case F_SETOWN_EX:
        {
            struct f_owner_exlock* arg = va_arg(va, struct f_owner_exlock*);
            va_end(va);
            return fcntl_f(fd, cmd, arg);
        }
        break;
    default:
        va_end(va);
        return fcntl_f(fd, cmd);
    }
}

int ioctl(int d, unsigned long int request, ...){
    va_list va;
    va_start(va, request);  
    void* arg = va_arg(va, void*);
    va_end(va);

    // 拦截 FIONBIO 
    if(FIONBIO == request){
        // FIONBIO 设置文件描述符的非阻塞模式
        bool user_nonblock = !!*(int*)arg;  // 将 int* 转为 bool（非零值为 true）
        FdCtx::ptr ctx = FdMgr::GetInstance()->get(d);
        if(!ctx || ctx->isClose() || !ctx->isSocket()){
            return ioctl_f(d, request, arg);
        }
        ctx->setUserNonblock(user_nonblock);
    }
    return ioctl_f(d, request, arg);
}

int getsockopt(int sockfd, int level, int optname, void *optval, socklen_t *optlen){
    return getsockopt_f(sockfd, level, optname, optval, optlen);
}

int setsockopt(int sockfd, int level, int optname, const void *optval, socklen_t optlen){
    if(!t_hook_enable){
        return setsockopt_f(sockfd, level, optname, optval, optlen);
    }
    // SOL_SOCKET 层级的超时选项
    if(level == SOL_SOCKET){
        // 有超时设置，在fd上下文中加入信息
        if(optname == SO_RCVTIMEO || optname == SO_SNDTIMEO){
            FdCtx::ptr ctx = FdMgr::GetInstance()->get(sockfd);
            if(ctx){
                const timeval* v = (const timeval*)optval;
                ctx->setTimeout(optname, v->tv_sec * 1000 + v->tv_usec / 1000);
            }
        }
    }
    return setsockopt_f(sockfd, level, optname, optval, optlen);
}
}