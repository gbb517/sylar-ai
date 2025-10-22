#pragma once

#include "noncopyable.h"
#include "mutex.h"

/*
    线程类
*/
class Thread : public Noncopyable{
public:
    typedef std::shared_ptr<Thread> ptr;
    Thread(std::function<void()> cb, const std::string& name);
    ~Thread();

    pid_t getId() const { return m_id;}
    std::string getName() const { return m_name; }
    void join();

    // 获取当前的线程指针
    static Thread* GetThis();

    // 获取当前的线程名称
    static std::string& GetName();

    // 设置当前线程名称
    static void SetName(const std::string &name);

private:
    // 线程执行函数
    static void* run(void* arg);

    // 线程id
    pid_t m_id = -1;
    // 线程结构
    pthread_t m_thread = 0;
    // 线程回调函数
    std::function<void()> m_cb;
    // 线程名字
    std::string m_name;
    // 信号量 -- 用于保证线程创建成功之后再执行对应方法
    Semaphore m_semaphore;
};