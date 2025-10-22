#pragma once

#include <functional>
#include <memory>
#include <string>
#include <list>
#include "thread.h"
#include "log.h"
#include "fiber.h"

/*
    协程调度器
    封装的是N-M协程调度器，内有线程池，支持协程在线程池切换
*/
class Scheduler{
public:
    typedef std::shared_ptr<Scheduler> ptr;
    typedef Mutex MutexType;

    /*
        协程调度器初始化
        threads 线程数
        use_caller 是否将当前线程也作为调度线程
        name

        use_caller=false: threads个线程均为调度线程，当前线程不参与
        use_caller=true（主线程参与调度）​: ​​1个主线程 + threads-1个子线程​​：主线程​额外承担调度职责(保留主协程，额外创建调度协程m_rootFiber)
    */
    Scheduler(size_t threads = 1, bool use_caller = true, const std::string &name = "Schedueler");

    virtual ~Scheduler(); 

    const std::string &getName() const {  return m_name;}
    
    //获取当前线程调度器指针
    static Scheduler *GetThis();

    // 获取当前线程的主协程
    static Fiber *GetMainFiber();

    /**
     * @brief 添加调度任务
     * @tparam FiberOrCb 调度任务类型，可以是协程对象或函数指针
     * @param[] fc 协程对象或指针
     * @param[] thread 指定运行该任务的线程号，-1表示任意线程
     */
    template <typename FiberOrCb>
    void schedule(FiberOrCb fc, int thread = -1){
        // 添加协程任务
        bool need_tickle = false;
        {
            MutexType::Lock lock(m_mutex);
            need_tickle = scheduleNoLock(fc, thread);
        }

        if(need_tickle){
            tickle();   // 唤醒idle协程
        }
    }

    // 启动调度
    void start();

    // 停止
    void stop();

protected:
    // 通知协程调度器有任务了
    virtual void tickle();
    
    // 协程调度函数
    void run();

    // 无任务调度时执行idle协程  idle协程是CPU的0号协程，
    virtual void idle();

    // 返回是否可以停止
    virtual bool stopping();

    // 设置当前的协程调度器
    void setThis();

    /*
        返回是否有空闲线程
        当调度协程进入idle时空闲线程数加1，从idle协程返回时空闲线程数减1
        (caller 算1个空闲协程)
     */  
    bool hasIdleThreads() { return m_idleThreadCount > 0;}

private:
    /**
     * @brief 添加调度任务，无锁
     * @tparam FiberOrCb 调度任务类型，可以是协程对象或函数指针
     * @param[] fc 协程对象或指针
     * @param[] thread 指定运行该任务的线程号，-1表示任意线程
     */
    template <typename FiberOrCb>
    bool scheduleNoLock(FiberOrCb fc, int thread = -1){
        // 任务队列为空， 第一次需要通知run
        bool need_tickle = m_tasks.empty();
        ScheduleTask task(fc, thread);
        if(task.fiber || task.cb){
            // 有协程任务或cb任务
            m_tasks.push_back(task);
        }
        return need_tickle;
    }

    //调度任务，协程/函数二选一，可指定在哪个线程上调度 
    struct ScheduleTask{
        Fiber::ptr fiber;       // 协程
        std::function<void()> cb;   // cb函数
        int thread;             // 执行线程号

        // 构造函数
        ScheduleTask(Fiber::ptr f, int thr){
            fiber = f;
            thread = thr;
        }

        ScheduleTask(Fiber::ptr *f, int thr){
            fiber.swap(*f);
            thread = thr;
        }

        ScheduleTask(std::function<void()> f, int thr){
            // 执行函数任务
            cb = f;
            thread = thr;
        }

        ScheduleTask() { thread = -1; }

        void reset(){
            fiber = nullptr;
            cb = nullptr;
            thread = -1;
        }
    };
    
    // 名称
    std::string m_name;
    // 互斥锁
    MutexType m_mutex;
    // 线程池
    std::vector<Thread::ptr> m_threads;
    // 任务队列
    std::list<ScheduleTask> m_tasks;
    // 线程池的线程ID数组
    std::vector<int> m_threadIds;
    // 工作线程数量，不包含use_caller的主线程
    size_t m_threadCount = 0;
    // 活跃线程数
    std::atomic<size_t> m_activeThreadCount = {0};
    // idle线程数
    std::atomic<size_t> m_idleThreadCount = {0};

    // 是否use caller 调度协程
    bool m_useCaller;
    // use_caller为true时，调度器所在线程的调度协程
    Fiber::ptr m_rootFiber;
    // use_caller为true时，调度器所在线程的id
    int m_rootThread = 0;

    // 是否正在停止
    bool m_stopping = false;

};