
#include <unistd.h>
#include <sys/epoll.h>
#include <fcntl.h>
#include <string.h>

#include "iomanager.h"
#include "log.h"
#include "macro.h"


static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

enum EpollCtlOp {
};

static std::ostream &operator<<(std::ostream &os, const EpollCtlOp &op){
    switch ((int)op){
#define XX(ctl) \
    case ctl:       \
        return os << #ctl;
        XX(EPOLL_CTL_ADD);      // case EPOLL_CTL_ADD:  ...
        XX(EPOLL_CTL_MOD);
        XX(EPOLL_CTL_DEL);
#undef XX
    default:
        return os << (int)op;
    }
}

static std::ostream &operator<<(std::ostream &os, const EPOLL_EVENTS events){
    if(!events){
        return os << "0";
    }
    bool first = true;
#define XX(E)           \
    if(events & E)  {   \
        if(!first){     \
            os << "|";  \
        }               \
        os << #E;       \
        first = false;  \
    }
    // 输出所设置的事件属性
    XX(EPOLLIN);
    XX(EPOLLPRI);
    XX(EPOLLOUT);
    XX(EPOLLRDNORM);
    XX(EPOLLRDBAND);
    XX(EPOLLWRNORM);
    XX(EPOLLWRBAND);
    XX(EPOLLMSG);
    XX(EPOLLERR);
    XX(EPOLLHUP);
    XX(EPOLLRDHUP);
    XX(EPOLLONESHOT);
    XX(EPOLLET);
#undef XX
    return os;
}

IOManager::FdContext::EventContext &IOManager::FdContext::getEventContext(IOManager::Event event){
    switch (event){
    case IOManager::READ:
        return read;    // 内部的读事件
    case IOManager::WRITE:
        return write;   // 内部的写事件
    default:
        SYLAR_ASSERT2(false, "getContext"); 
    }
    throw std::invalid_argument("getContext invalid event");
}

void IOManager::FdContext::resetEventContext(IOManager::FdContext::EventContext &ctx){
    ctx.scheduler = nullptr;
    ctx.fiber.reset();
    ctx.cb = nullptr;
}

void IOManager::FdContext::triggerEvent(IOManager::Event event){
    // 待触发的事件必须已被注册过--是否与fdContext 中注册的事件类型一致
    SYLAR_ASSERT(events & event);
    /**
     * 清除该事件，表示不再关注该事件了
     * 也就是说，注册的IO事件是一次性的，如果想持续关注某个socket fd的读写事件，那么每次触发事件之后都要重新添加
     */
    // 清除已触发的事件标志(想触发的event)
    events = (Event)(events & ~event);
    // 调度对应的协程
    EventContext &ctx = getEventContext(event);
    // push 到调度器队列
    if(ctx.cb){
        // 如果回调函数
        ctx.scheduler->schedule(ctx.cb);
    }else {
        // 如果是协程
        ctx.scheduler->schedule(ctx.fiber);
    }
    // 清空
    resetEventContext(ctx);
    return;    
}

IOManager::IOManager(size_t threads, bool use_caller, const std::string &name)
    : Scheduler(threads, use_caller, name){
    m_epfd = epoll_create(5000);    // epoll树根
    SYLAR_ASSERT(m_epfd > 0);   // 有效

    // 用于线程间通信
    // m_tickleFds[0]：读端（加入epoll监控）
    // m_tickleFds[1]：写端（用于唤醒阻塞的epoll_wait）
    int rt = pipe(m_tickleFds);
    SYLAR_ASSERT(!rt);

    // 关注pipe读句柄的可读事件，用于tickle协程
    epoll_event event;
    memset(&event, 0, sizeof(epoll_event));
    // 写入 读事件（idle通知事件） ET 边沿触发
    event.events = EPOLLIN | EPOLLET;
    event.data.fd = m_tickleFds[0];

    // 非阻塞方式，配合边缘触发
    rt = fcntl(m_tickleFds[0], F_SETFL, O_NONBLOCK);
    SYLAR_ASSERT(!rt);

    // 加入 读事件 -- 用于后续唤醒调度协程
    rt = epoll_ctl(m_epfd, EPOLL_CTL_ADD, m_tickleFds[0], &event);
    SYLAR_ASSERT(!rt);

    contextResize(32);
    start();
}

IOManager::~IOManager(){
    // 调度器关闭--协程全部调度完成
    stop();

    close(m_epfd);  // 关闭epoll树fd
    close(m_tickleFds[0]);  // 关闭tickle的管道
    close(m_tickleFds[1]);

    // 将所有事件上下文全部del
    for(auto &fdctx : m_fdContexts){
        if(fdctx){
            delete fdctx;
        }
    }
}

void IOManager::contextResize(size_t size){
    m_fdContexts.resize(size);

    for(size_t i = 0; i < m_fdContexts.size(); i++){
        if(!m_fdContexts[i]){
            m_fdContexts[i] = new FdContext;
            m_fdContexts[i]->fd = i;
        }
    }
}

int IOManager::addEvent(int fd, IOManager::Event event, std::function<void()> cb){
    // 找到fd对应的FdContext，如果不存在，那就分配一个
    FdContext *fd_ctx = nullptr;        // 使用指针指向对应fd的上下文
    RWMutexType::ReadLock lock(m_mutex);
    if((int)m_fdContexts.size() > fd){
        fd_ctx = m_fdContexts[fd];  // 导出对应上下文
        lock.unlock();
    } else {
        lock.unlock();
        RWMutexType::WriteLock lock2(m_mutex);
        contextResize(fd * 1.5);    // 扩大
        fd_ctx = m_fdContexts[fd];
    }

    // 同一个fd不允许重复添加相同的事件
    FdContext::MutexType::Lock lock2(fd_ctx->mutex);
    if(SYLAR_UNLIKELY(fd_ctx->events & event)){
        SYLAR_LOG_ERROR(g_logger) << "addEvent assert fd = " << fd
                                  << " event = " << (EPOLL_EVENTS)event
                                  << " fd_ctx.event = " << (EPOLL_EVENTS)fd_ctx->events;
        SYLAR_ASSERT(!(fd_ctx->events & event));
    }

    // 将新的事件加入epoll_wait，使用epoll_event的私有指针存储FdContext的位置
    // 如果之前就有事件则是修改事件类型，否则是添加新的
    int op = fd_ctx->events ? EPOLL_CTL_MOD : EPOLL_CTL_ADD;
    epoll_event epevent;
    epevent.events = EPOLLET | fd_ctx->events | event;
    epevent.data.ptr = fd_ctx;  // 内部数据结构

    int rt = epoll_ctl(m_epfd, op, fd, &epevent);
    if(rt){
        SYLAR_LOG_ERROR(g_logger) << "epoll_ctl(" << m_epfd << ", "
                                  << (EpollCtlOp)op << ", " << fd << ", " << (EPOLL_EVENTS)epevent.events << "):"
                                  << rt << " (" << errno << ") (" << strerror(errno) << ") fd_ctx->events="
                                  << (EPOLL_EVENTS)fd_ctx->events;
        // 失败
        return -1;
    }

    // 待执行IO事件数加1
    m_pendingEventCount++;

    // 找到这个fd的event事件对应的EventContext，对其中的scheduler, cb, fiber进行赋值
    fd_ctx->events = (Event)(fd_ctx->events | event);
    // 得到内部对应Event的eventctx
    FdContext::EventContext &event_ctx = fd_ctx->getEventContext(event);
    SYLAR_ASSERT(!event_ctx.scheduler && !event_ctx.fiber && !event_ctx.cb);

    // 赋值scheduler和回调函数，如果回调函数为空，则把当前协程当成回调执行体
    // 返回当前线程对应调度协程
    event_ctx.scheduler = Scheduler::GetThis();
    if(cb){
        event_ctx.cb = cb;
    }else {
        event_ctx.fiber = Fiber::GetThis();
        SYLAR_ASSERT2(event_ctx.fiber->getState() == Fiber::RUNNING, "state = " << event_ctx.fiber->getState());
    }
    return 0;
}

bool IOManager::delEvent(int fd, IOManager::Event event){
    // 找到fd对应的FdContext
    RWMutexType::ReadLock lock(m_mutex);        // 加锁是为了找对应fd事件上下文
    if((int)m_fdContexts.size() <= fd){
        // 找不到
        return false;
    }
    FdContext *fd_ctx = m_fdContexts[fd];
    lock.unlock();

    FdContext::MutexType::Lock lock2(fd_ctx->mutex);    // 加锁是为了fd_ctx中的event属性
    if(SYLAR_UNLIKELY(!(fd_ctx->events & event))){
        // 不存在指定的event
        return false;
    }

    // 清除指定的事件，表示不关心这个事件了，如果清除之后结果为0，则从epoll_wait中删除该文件描述符
    Event new_events = (Event)(fd_ctx->events & ~event);
    int op = new_events ? EPOLL_CTL_MOD : EPOLL_CTL_DEL ;   // 1-EPOLL_CTL_MOD : 0-EPOLL_CTL_DEL
    epoll_event epevent;
    epevent.events = EPOLLET | new_events;
    epevent.data.ptr = fd_ctx;

    int rt = epoll_ctl(m_epfd, op, fd, &epevent);
    if(rt){
        // 非0 失败
        SYLAR_LOG_ERROR(g_logger) << "epoll_ctl(" << m_epfd << ", "
                                  << (EpollCtlOp)op << ", " << fd << ", " << (EPOLL_EVENTS)epevent.events << "):"
                                  << rt << " (" << errno << ") (" << strerror(errno) << ")";
        return false;
    }

    // 待执行事件数减1
    --m_pendingEventCount;
    // 重置该fd对应的event事件上下文
    fd_ctx->events = new_events;
    FdContext::EventContext &event_ctx = fd_ctx->getEventContext(event);
    fd_ctx->resetEventContext(event_ctx);       // 将指定删除的事件清空
    return true;
}

bool IOManager::cancelEvent(int fd, IOManager::Event event){
    // 找到fd对应的FdContext
    RWMutexType::ReadLock lock(m_mutex);        // 加锁是为了找对应fd事件上下文
    if((int)m_fdContexts.size() <= fd){
        // 找不到
        return false;
    }
    FdContext *fd_ctx = m_fdContexts[fd];
    lock.unlock();

    FdContext::MutexType::Lock lock2(fd_ctx->mutex);
    if (SYLAR_UNLIKELY(!(fd_ctx->events & event))) {
        return false;
    }

    // 删除事件
    Event new_events = (Event)(fd_ctx->events & ~event);
    int op           = new_events ? EPOLL_CTL_MOD : EPOLL_CTL_DEL;
    epoll_event epevent;
    epevent.events   = EPOLLET | new_events;
    epevent.data.ptr = fd_ctx;

    int rt = epoll_ctl(m_epfd, op, fd, &epevent);
    if (rt) {
        SYLAR_LOG_ERROR(g_logger) << "epoll_ctl(" << m_epfd << ", "
                                  << (EpollCtlOp)op << ", " << fd << ", " << (EPOLL_EVENTS)epevent.events << "):"
                                  << rt << " (" << errno << ") (" << strerror(errno) << ")";
        return false;
    }

    // 删除之前触发一次事件  内部会清除执行的事件
    fd_ctx->triggerEvent(event);
    // 活跃事件数减1
    --m_pendingEventCount;
    return true;
}

bool IOManager::cancelAll(int fd){
    // 找到fd对应的FdContext
    RWMutexType::ReadLock lock(m_mutex);        // 加锁是为了找对应fd事件上下文
    if((int)m_fdContexts.size() <= fd){
        // 找不到
        return false;
    }
    FdContext *fd_ctx = m_fdContexts[fd];
    lock.unlock();

    FdContext::MutexType::Lock lock2(fd_ctx->mutex);
    if(!fd_ctx->events){
        // 没有事件 
        return false;
    }

    // 删除fd对应的全部事件
    int op = EPOLL_CTL_DEL;
    epoll_event epevent;
    epevent.events = 0;
    epevent.data.ptr = fd_ctx;

    int rt = epoll_ctl(m_epfd, op, fd, &epevent);
    if(rt){
        SYLAR_LOG_ERROR(g_logger) << "epoll_ctl(" << m_epfd << ", "
                                  << (EpollCtlOp)op << ", " << fd << ", " << (EPOLL_EVENTS)epevent.events << "):"
                                  << rt << " (" << errno << ") (" << strerror(errno) << ")";
        return false;
    }

    // 触发全部已注册的事件
    if(fd_ctx->events & READ){
        fd_ctx->triggerEvent(READ);
        --m_pendingEventCount;
    }
    if(fd_ctx->events & WRITE){
        fd_ctx->triggerEvent(WRITE);
        --m_pendingEventCount;
    }

    SYLAR_ASSERT(fd_ctx->events == 0);  // 判断是否全部都执行完了
    return true;
}

IOManager *IOManager::GetThis(){
    return dynamic_cast<IOManager*>(Scheduler::GetThis());
}

/**
 * 通知调度协程、也就是Scheduler::run()从idle中退出
 * Scheduler::run()每次从idle协程中退出之后，都会重新把任务队列里的所有任务执行完了再重新进入idle
 * 如果没有调度线程处理于idle状态，那也就没必要发通知了
 */
void IOManager::tickle(){
    // 通知去执行任务，而不是空转了idle
    SYLAR_LOG_DEBUG(g_logger) << "tickle";
    if(!hasIdleThreads()){
        return;
    }
    int rt = write(m_tickleFds[1], "T", 1);
    SYLAR_ASSERT(rt == 1);
}

bool IOManager::stopping() {
    uint64_t timeout = 0;
    return stopping(timeout);
}

/**
 * 调度器无调度任务时会阻塞idle协程上，对IO调度器而言，idle状态应该关注两件事，
 * 一是有没有新的调度任务，对应Schduler::schedule()，如果有新的调度任务，那应该立即退出idle状态，并执行对应的任务；
 * 二是关注当前注册的所有IO事件有没有触发，如果有触发，那么应该执行IO事件对应的回调函数
 */
void IOManager::idle(){
    SYLAR_LOG_DEBUG(g_logger) << "idle";

    // 一次epoll_wait最多检测256个就绪事件，如果就绪事件超过了这个数，那么会在下轮epoll_wati继续处理
    const uint64_t MAX_EVENTS = 256;
    epoll_event *events = new epoll_event[MAX_EVENTS];
    std::shared_ptr<epoll_event> shared_events(events, [](epoll_event *ptr){
        delete[] ptr;   // 删除函数--没有引用时删除
    });

    // 持续监听事件直到调度器停止
    while(true){
        // 获取下一个定时器的超时时间，顺便判断调度器是否停止
        uint64_t next_timeout = 0;
        if( SYLAR_UNLIKELY(stopping(next_timeout))) {
            // 超时退出
            SYLAR_LOG_DEBUG(g_logger) << "name=" << getName() << "idle stopping exit";
            break;
        }

        // 阻塞在epoll_wait上，等待事件发生或定时器超时
        int rt = 0;
        do{
            // 默认超时时间5秒，如果下一个定时器的超时时间大于5秒，
            // 仍以5秒来计算超时，避免定时器超时时间太大时，epoll_wait一直阻塞
            static const int MAX_TIMEOUT = 5000;
            if(next_timeout != ~0ull){  
                next_timeout = std::min((int)next_timeout, MAX_TIMEOUT);
            } else{
                next_timeout = MAX_TIMEOUT;
            }

            // 获取触发的事件
            rt = epoll_wait(m_epfd, events, MAX_EVENTS, (int)next_timeout);
            if(rt < 0 && errno == EINTR){
                // 重启
                continue;
            } else {
                // 报错 或 有事件
                break;
            }
        }while(true);

        // 收集所有已超时的定时器，执行回调函数
        std::vector<std::function<void()>> cbs;
        listExpiredCb(cbs);
        if(!cbs.empty()){
            for(const auto &cb : cbs){
                schedule(cb);   // push 任务队列
            }
            cbs.clear();
        }

        // 遍历所有发生的事件，根据epoll_event的私有指针找到对应的FdContext，进行事件处理
        for(int i = 0; i < rt; i++){
            epoll_event &event = events[i];
            if(event.data.fd == m_tickleFds[0]){
                // 通知事件--m_tickleFds[0]用于通知协程调度，这时只需要把管道里的内容读完即可
                // 读取管道数据以响应调度器唤醒请求
                uint8_t dummy[256];
                while(read(m_tickleFds[0], dummy, sizeof(dummy)) > 0)
                    ;
                continue;
            }

            // 其他事件
            FdContext *fd_ctx = (FdContext*) event.data.ptr;
            FdContext::MutexType::Lock lock(fd_ctx->mutex);
            /**
             * EPOLLERR: 出错，比如写读端已经关闭的pipe
             * EPOLLHUP: 套接字对端关闭
             * 出现这两种事件，应该同时触发fd的读和写事件，否则有可能出现注册的事件永远执行不到的情况
             * 强制触发读写事件以避免事件丢失
             */ 
            if(event.events & (EPOLLERR | EPOLLHUP)){
                event.events |= (EPOLLIN | EPOLLOUT) & fd_ctx->events;
            }
            int real_events = NONE;
            if(event.events & EPOLLIN){
                real_events |= READ;
            }
            if(event.events & EPOLLOUT){
                real_events |= WRITE;
            }

            if ((fd_ctx->events & real_events) == NONE) {
                // 没有这个事件，跳过
                continue;
            }

            // 剔除已经发生的事件，将剩下的事件重新加入epoll_wait
            int left_events = (fd_ctx->events & ~real_events);  // 剩余事件
            int op = left_events ? EPOLL_CTL_MOD : EPOLL_CTL_DEL; // 剩余还有事件则是mod，否则del
            event.events = EPOLLET | left_events;

            int rt2 = epoll_ctl(m_epfd, op, fd_ctx->fd, &event);
            if(rt2){
                SYLAR_LOG_ERROR(g_logger) << "epoll_ctl(" << m_epfd << ", "
                                          << (EpollCtlOp)op << ", " << fd_ctx->fd << ", " << (EPOLL_EVENTS)event.events << "):"
                                          << rt2 << " (" << errno << ") (" << strerror(errno) << ")";
                continue;
            }

            // 处理触发的事件，也就是让调度器调度指定的函数或协程（push队列）
            if(real_events & READ){
                fd_ctx->triggerEvent(READ);
                --m_pendingEventCount;
            }
            if(real_events & WRITE){
                fd_ctx->triggerEvent(WRITE);
                --m_pendingEventCount;
            }    
        } // 触发的事件全部遍历完了

        /**
         * 一旦处理完所有的事件，idle协程yield，这样可以让调度协程(Scheduler::run)重新检查是否有新任务要调度
         * 上面triggerEvent实际也只是把对应的fiber重新加入调度，要执行的话还要等idle协程退出
         */ 
        Fiber::ptr cur = Fiber::GetThis(); // 获取当前运行idle的协程
        auto raw_ptr = cur.get();   // 提取原始指针（避免智能指针析构影响）
        cur.reset();    // 显式释放智能指针所有权，引用--

        raw_ptr->yield(); // 返回调度协程
        // idle协程运行 → yield() → 调度器执行任务A → 任务A结束 → 调度器发现队列空 → 切换回idle协程 → 下一轮epoll_wait
    }
}

bool IOManager::stopping(uint64_t& timeout){
    // 对于IOManager而言，必须等所有待调度的IO事件都执行完了才可以退出
    // 增加定时器功能后，还应该保证没有剩余的定时器待触发
    timeout = getNextTimer();   //  获取最近是定时器触发时间
    // 当 没有定时器事件 和 IO事件为0 和 已经设置stop状态
    return timeout == ~0ull && m_pendingEventCount == 0 && Scheduler::stopping();
}

void IOManager::onTimerInsertedAtFront() {
    tickle();
}