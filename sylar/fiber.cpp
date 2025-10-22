#include <atomic>
#include "fiber.h"
#include "log.h"
#include "config.h"
#include "macro.h"
#include "scheduler.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

// 全局静态变量，协程ID
static std::atomic<uint64_t> s_fiber_id{0};
// 全局静态变量, 统计协程数量
static std::atomic<uint64_t> s_fiber_count{0};

// 线程静态变量，当前线程运行的协程 
static thread_local Fiber* t_fiber = nullptr;
// 线程静态变量, 当前线程的主协程
static thread_local Fiber::ptr t_thread_fiber = nullptr;

// 协程栈大小，可通过配置文件获取，默认128k
static ConfigVar<uint32_t>::ptr g_fiber_stack_size = 
    Config::Lookup<uint32_t>("fiber.stack_size", 128*1024, "fiber stack size");


/*
    malloc栈内存分配器
*/
class MallocStackAllocator {
public:
    static void *Alloc(size_t size) {  return malloc(size);}
    static void Dealloc(void *vp, size_t size) {  return free(vp);}
};
using StackAllocator = MallocStackAllocator;

uint64_t Fiber::GetFiberId(){
    // 如果当前有运行协程
    if(t_fiber){
        return t_fiber->getId();
    }
    return 0;
}

Fiber::Fiber(){
    // 将当前协程最为当前线程运行的协程
    SetThis(this);
    m_state = RUNNING;

    // 保存上下文
    if(getcontext(&m_ctx)){
        SYLAR_ASSERT2(false, "getcontext");
    }

    ++s_fiber_count;
    m_id = s_fiber_id++;    // 从0开始

    SYLAR_LOG_DEBUG(g_logger) << "Fiber::Fiber() main id = " << m_id;
}

void Fiber::SetThis(Fiber *f) { 
    t_fiber = f; 
}

// 获取当前协程，同时充当初始化当前线程主协程的作用，这个函数在使用协程之前要调用一下
Fiber::ptr Fiber::GetThis(){
    // 如果当前有正在运行的协程，直接返回
    if(t_fiber){
        return t_fiber->shared_from_this();
    }
    // 如果没有当前运行协程，需要初始化
    Fiber::ptr main_fiber(new Fiber);   // 调用无参构造——设置当前运行协程环境
    SYLAR_ASSERT(t_fiber == main_fiber.get());
    t_thread_fiber = main_fiber;
    return t_fiber->shared_from_this();
}

Fiber::Fiber(std::function<void()> cb, size_t stacksize, bool run_in_scheduler)
    : m_id(s_fiber_id++)
    , m_cb(cb)
    , m_runInScheduler(run_in_scheduler){
    ++s_fiber_count;
    // 没有设置就从配置中获取
    m_stacksize = stacksize ? stacksize : g_fiber_stack_size->getValue();
    m_stack = StackAllocator::Alloc(m_stacksize);

    if(getcontext(&m_ctx)){
        // 获取当前上下文
        SYLAR_ASSERT2(false, "getcontext");
    }

    // 设置上下文内容
    m_ctx.uc_link = nullptr;
    m_ctx.uc_stack.ss_sp = m_stack;
    m_ctx.uc_stack.ss_size = m_stacksize;

    // 绑定一个上下文（ucontext_t）到指定的函数​​，
    // 当该上下文被激活（通过 setcontext 或 swapcontext）时，程序会跳转到该函数执行
    makecontext(&m_ctx, &Fiber::MainFunc, 0);

    SYLAR_LOG_DEBUG(g_logger) << "Fiber::Fiber() id = " << m_id;
}

// 线程的主协程析构时需要特殊处理，因为主协程没有分配栈和cb
Fiber::~Fiber(){
    SYLAR_LOG_DEBUG(g_logger) << "Fiber::~Fiber() id = " << m_id;
    --s_fiber_count;
    if(m_stack){
        // 有栈，说明是子协程，需要确保子协程一定是结束状态
        SYLAR_ASSERT(m_state == TERM);
        StackAllocator::Dealloc(m_stack, m_stacksize);
        SYLAR_LOG_DEBUG(g_logger) << "dealloc stack, id = " << m_id;
    } else{
        // 说明是主协程
        SYLAR_ASSERT(!m_cb);        // 主协程没有cb
        SYLAR_ASSERT(m_state == RUNNING); // 主协程是运行状态

        Fiber* cur = t_fiber;
        if(cur == this){
            // 若当前协程是自身，重置线程局部变量
            SetThis(nullptr);
        }
    }
}

// 这里为了简化状态管理，强制只有TERM状态的协程才可以重置，但其实刚创建好但没执行过的协程也应该允许重置的
void Fiber::reset(std::function<void()> cb){
    // 子协程 以及 TERM状态
    SYLAR_ASSERT(m_stack);
    SYLAR_ASSERT(m_state == TERM);

    m_cb = cb;
    if(getcontext(&m_ctx)){
        SYLAR_ASSERT2(false, "getcontext");
    }

    m_ctx.uc_link          = nullptr;
    m_ctx.uc_stack.ss_sp   = m_stack;
    m_ctx.uc_stack.ss_size = m_stacksize;
    
    makecontext(&m_ctx, &Fiber::MainFunc, 0);
    m_state = READY;
}

void Fiber::resume(){
    // 变更状态
    SYLAR_ASSERT(m_state != TERM && m_state != RUNNING);
    // 将当前运行协程设置为自己
    SetThis(this);
    m_state = RUNNING;

    // 如果协程参与调度器调度，那么应该和调度器的主协程进行swap，而不是线程主协程
    if(m_runInScheduler){
        // 交换成当前协程的上下文
        if(swapcontext(&(Scheduler::GetMainFiber()->m_ctx), &m_ctx)){
            SYLAR_ASSERT2(false, "swapcontext");
        }
    } else {
        if(swapcontext(&(t_thread_fiber->m_ctx), &m_ctx)){
            SYLAR_ASSERT2(false, "swapcontext");
        }
    }
}

void Fiber::yield(){
    // 协程运行完之后会自动yield一次，用于回到主协程，此时状态已为结束状态
    SYLAR_ASSERT(m_state == RUNNING || m_state == TERM);
    if(m_state != TERM){
        m_state = READY;
    }

    if(m_runInScheduler){
        SetThis(Scheduler::GetMainFiber());
        if(swapcontext(&m_ctx, &(Scheduler::GetMainFiber()->m_ctx))){
            SYLAR_ASSERT2(false, "swapcontext");
        }
    }else {
        SetThis(t_thread_fiber.get());
        if(swapcontext(&m_ctx, &(t_thread_fiber->m_ctx))){
            SYLAR_ASSERT2(false, "swapcontext");
        }
    }
}

void Fiber::MainFunc(){
    // 协程执行函数
    Fiber::ptr cur = GetThis(); // GetThis()的shared_from_this()方法让引用计数加1
    SYLAR_ASSERT(cur);

    // 执行协程任务​
    cur->m_cb();        // 还在运行中间中断，但状态和其他变量还没变
    cur->m_cb = nullptr;
    cur->m_state = TERM;

    // 减一引用
    auto raw_ptr = cur.get();
    cur.reset();
    raw_ptr->yield();
}
