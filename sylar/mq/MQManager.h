#pragma once 

#include <SimpleAmqpClient/SimpleAmqpClient.h>
#include <memory>
#include <atomic>
#include <vector>
#include <iostream>
#include <chrono>

#include "sylar/thread.h"
#include "sylar/mutex.h"
#include "sylar/singleton.h"

class MQManager{
public:
    typedef Mutex MutexType;
    
    void publish(const std::string& queue, const std::string& msg);

    MQManager(size_t poolSize = 5);

private:
    struct MQConn{
        typedef std::shared_ptr<MQConn> ptr;
        typedef Mutex MutexType;

        AmqpClient::Channel::ptr_t m_channel;
        MutexType m_mtx;
    };

    MQManager(const MQManager&) = delete;
    MQManager& operator=(const MQManager&) = delete;

    std::vector<MQConn::ptr> m_pool_;
    size_t m_poolSize;
    std::atomic<size_t> m_counter;
};

typedef Singleton<MQManager> MQMgr;

class RabbitMQThreadPool{
public:
    typedef std::function<void(const std::string&)> HandlerFunc;

    RabbitMQThreadPool(const std::string& host, const std::string& queue, int thread_num, HandlerFunc handler)
        : m_stop(false), m_queueName(queue), m_threadNum(thread_num), m_rabbitmqHost(host), m_handler(handler){
    }

    void start();
    void shutdown();

    ~RabbitMQThreadPool(){
        shutdown();
    }
private:
    void worker(int id);

    std::vector<Thread::ptr> m_workers;
    std::atomic<bool> m_stop;
    std::string m_queueName;
    int m_threadNum;
    std::string m_rabbitmqHost;
    HandlerFunc m_handler;
};