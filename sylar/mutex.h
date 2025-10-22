#pragma once 

#include <thread>
#include <memory>
#include <functional>
#include <pthread.h>
#include <semaphore>
#include <stdint.h>
#include <atomic>
#include <list>

#include "noncopyable.h"

/*
    信号量
*/
class Semaphore : public Noncopyable{
public:
    Semaphore(uint32_t count = 0);
    ~Semaphore();
    // 获取信号量
    void wait();
    // 释放信号量
    void notify();

private:
    sem_t m_semaphore;

};

/*
    局部锁的模板实现
*/
template <typename T>
struct ScopedLockImpl {
public:
    ScopedLockImpl(T &mutex)
        : m_mutex(mutex){
        m_mutex.lock();
        m_locked = true;
    }

    ~ScopedLockImpl(){
        unlock();
    }

    void lock(){
        if(!m_locked){
            m_mutex.lock();
            m_locked = true;
        }
    }

    void unlock(){
        if(m_locked){
            m_mutex.unlock();
            m_locked = false;
        }
    }
private:
    // mutex
    T& m_mutex;
    // 是否已上锁
    bool m_locked;
};

/*
    局部读锁模板实现
*/
template<class T>
struct ReadScopedLockImpl {
public:
    ReadScopedLockImpl(T& mutex)
        : m_mutex(mutex){
        m_mutex.rdlock();
        m_locked = true;
    }

    ~ReadScopedLockImpl(){
        unlock();
    }

    void lock(){
        if(!m_locked){
            m_mutex.rdlock();
            m_locked = true;
        }
    }

    void unlock(){
        if(m_locked){
            m_mutex.unlock();
            m_locked = false;   
        }
    }

private:
    T& m_mutex;
    bool m_locked;
};

/*
    局部写锁模板实现
*/
template<class T>
struct WriteScopedLockImpl {
public:
    WriteScopedLockImpl(T& mutex)
        :m_mutex(mutex){
        m_mutex.wrlock();
        m_locked = true;
    }

    ~WriteScopedLockImpl() {
        unlock();
    }

    void lock() {
        if(!m_locked) {
            m_mutex.wrlock();
            m_locked = true;
        }
    }

    void unlock() {
        if(m_locked) {
            m_mutex.unlock();
            m_locked = false;
        }
    }

private:
    T& m_mutex;
    bool m_locked;

};

/*
    互斥量
    Noncopyable 默认private继承（class 定义的派生类）
*/
class Mutex : Noncopyable {
public:
    // 局部锁
    typedef ScopedLockImpl<Mutex> Lock;

    Mutex(){
        pthread_mutex_init(&m_mutex, nullptr);
    }

    ~Mutex(){
        pthread_mutex_destroy(&m_mutex);
    }

    void lock(){
        pthread_mutex_lock(&m_mutex);
    }

    void unlock() {
        pthread_mutex_unlock(&m_mutex);
    }
private:
    // mutex
    pthread_mutex_t m_mutex;
};

/*
    空锁(用于调试)
*/
class NullMutex : Noncopyable{
public:
    // 局部锁
    typedef ScopedLockImpl<NullMutex> Lock;

    NullMutex(){}
    ~NullMutex(){}
    void lock(){}
    void unlock(){}
    
};

/*
    读写互斥量
*/
class RWMutex : Noncopyable{
public:

    /*
        作用域内自动获取读锁，并在离开作用域时自动释放读锁
        {
            RWMutex::ReadLock lock(rwMutex); // 自动加读锁
            // 临界区（读操作）
        } // 自动解锁
        类似于lock_guard
    */
    // 局部读锁    
    typedef ReadScopedLockImpl<RWMutex> ReadLock;
    // 局部写锁
    typedef WriteScopedLockImpl<RWMutex> WriteLock;

    RWMutex(){
        pthread_rwlock_init(&m_lock, nullptr);
    }

    ~RWMutex(){
        pthread_rwlock_destroy(&m_lock);
    }

    void rdlock(){
        pthread_rwlock_rdlock(&m_lock);
    }

    void wrlock() {
        pthread_rwlock_wrlock(&m_lock);
    }

    void unlock() {
        pthread_rwlock_unlock(&m_lock);
    }

private:
    // 读写锁
    pthread_rwlock_t m_lock;
};

/*
    空读写锁(用于调试)
*/
class NullRWMutex : Noncopyable {
public:
    // 局部读锁
    typedef ReadScopedLockImpl<NullMutex> ReadLock;
    // 局部写锁
    typedef WriteScopedLockImpl<NullMutex> WriteLock;

    NullRWMutex() {}
    ~NullRWMutex() {}

    void rdlock() {}
    void wrlock() {}
    void unlock() {}
};

/*
    自旋锁
*/
class Spinlock : Noncopyable {
public:
    // 局部锁
    typedef ScopedLockImpl<Spinlock> Lock;

    Spinlock(){
        pthread_spin_init(&m_mutex, 0);
    }

    ~Spinlock(){
        pthread_spin_destroy(&m_mutex);
    }

    void lock(){
        pthread_spin_lock(&m_mutex);
    }

    void unlock() {
        pthread_spin_unlock(&m_mutex);
    }
private:
    // 自旋锁
    pthread_spinlock_t m_mutex;
};

/*
    原子锁
*/
class CASLock : Noncopyable {
public:
    // 局部锁
    typedef ScopedLockImpl<CASLock> Lock;

    CASLock() {
        m_mutex.clear();
    }

    ~CASLock(){ }

    void lock(){
        // 原子地设置 std::atomic_flag 的状态为 true 并返回其旧值
        // std::memory_order_acquire确保当前线程的后续读操作不会重排到该操作之前。
        while(std::atomic_flag_test_and_set_explicit(&m_mutex, std::memory_order_acquire));
    }

    void unlock(){
        std::atomic_flag_clear_explicit(&m_mutex, std::memory_order_release);
    }

private:
    // 原子状态
    volatile std::atomic_flag m_mutex;
};