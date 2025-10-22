#pragma once

#include <functional>
#include <ucontext.h>
#include <memory>
#include "thread.h"

/*
    协程类
*/
class Fiber : public std::enable_shared_from_this<Fiber>{
public:
    typedef std::shared_ptr<Fiber> ptr;

    /*
        协程状态
        在sylar基础上进行了状态简化，只定义三态转换关系，
            正在运行(RUNNING)--初始状态
            准备运行(READY)--只要未结束也非运行态
            运行结束(TERM)--结束
    */
    enum State{
        /// 就绪态，刚创建或者yield之后的状态
        READY,
        /// 运行态，resume之后的状态
        RUNNING,
        /// 结束态，协程的回调函数执行完之后为TERM状态
        TERM
    };

    /*
        有参构造函数，用于用户协程的构造
            cb 协程入口函数
            stacksize 栈大小
            run_in_scheduler 本协程是否参与调度器调度
    */
    Fiber(std::function<void()> cb, size_t stacksize = 0, bool run_in_scheduler = true);

    // 析构函数
    ~Fiber();

    /*
        重置协程状态和入口函数，复用栈空间，不重新创建栈
    */
    void reset(std::function<void()> cb);

    /*
        将当前协程切到到执行状态
        当前协程和正在运行的协程进行交换swap，前者状态变为RUNNING，后者状态变为READY
            交换上下文内容、状态
    */
    void resume();

    /*
        当前协程让出执行权
        当前协程与上次resume时退到后台的协程进行交换，前者状态变为READY，后者状态变为RUNNING
    */
    void yield();

    //获取协程ID
    uint64_t getId() const {  return m_id;}

    //获取状态
    State getState() const {  return m_state;}

    // 设置当前正在运行的协程，即设置线程局部变量t_fiber的值
    static void SetThis(Fiber* f);

    /*
        获取当前运行的协程
            如果当前线程还未创建协程，则创建线程的第一个协程作为主协程。
            如果线程需要创建协程，先调用Fiber::GetThis()初始化主协程
    */
    static Fiber::ptr GetThis();

    // 获取总协程数
    static uint64_t TotalFibers();

    // 协程入口函数
    static void MainFunc();

    // 获取当前协程id
    static uint64_t GetFiberId();

private:
    /*    
        无参构造函数，只用于主协程的构造
    */
    Fiber();

    // 协程id
    uint64_t m_id = 0;
    // 协程state
    State m_state = READY;
    // 栈大小
    uint32_t m_stacksize = 0;
    // 协程上下文
    ucontext_t m_ctx;
    // 协程栈地址
    void* m_stack = nullptr;
    // 协程入口函数
    std::function<void()> m_cb;
    // 本协程是否参与调度器调度
    bool m_runInScheduler;
};