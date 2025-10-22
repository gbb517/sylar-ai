
#include "thread.h"
#include "log.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

// 线程局部变量, 用于在全局访问当前线程信息。
static thread_local Thread* t_thread = nullptr;     // 线程变量
static thread_local std::string t_thread_name = "UNKNOW";

//构造线程对象，传入回调函数
Thread::Thread(std::function<void()> cb, const std::string& name)
    : m_cb(cb)
    , m_name(name){
    if(name.empty()){
        m_name = "UNKNOW";
    }
    // 创建线程 -- 存储线程ID的指针, 默认线程属性, 线程函数, 参数传递给Thread::run
    int rt = pthread_create(&m_thread, nullptr, &Thread::run, this);
    if (rt) {
        SYLAR_LOG_ERROR(g_logger) << "pthread_create thread fail, rt=" << rt
                                  << " name=" << name;
        throw std::logic_error("pthread_create error");
    }
    m_semaphore.wait();
}

Thread::~Thread(){
    if(m_thread){
        pthread_detach(m_thread);
    }
}

void Thread::join(){
    if(m_thread){
        // 成功返回0：指定线程，接收的返回值 
        int rt = pthread_join(m_thread, nullptr);
        if(rt){
            // 失败
            SYLAR_LOG_ERROR(g_logger) << "pthread_join thread fail, rt=" << rt
                                      << " name=" << m_name;
            throw std::logic_error("pthread_join error");
        }
        m_thread = 0;
    }
}

void* Thread::run(void* arg){
    Thread *thread = (Thread*)arg;
    t_thread = thread;
    t_thread_name = thread->m_name;
    thread->m_id = syscall(SYS_gettid);
    pthread_setname_np(pthread_self(), thread->m_name.substr(0, 15).c_str());

    std::function<void()> cb;
    cb.swap(thread->m_cb);      // 接收回调函数 -- 交换避免拷贝

    thread->m_semaphore.notify();

    cb();   // 运行
    return 0;
}

Thread* Thread::GetThis(){
    return t_thread;
}

std::string& Thread::GetName(){
    return t_thread_name;
}

void Thread::SetName(const std::string &name){
    if(name.empty()){
        return;
    }
    if(t_thread){
        t_thread->m_name = name;
    }
    t_thread_name = name;
}

