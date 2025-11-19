#pragma once
#include "sylar/sylar.h"
#include "MQManager.h"
#include <string>
#include <memory>
#include <SimpleAmqpClient/SimpleAmqpClient.h>

class MQConsumer{
public:
    typedef std::shared_ptr<MQConsumer> ptr;

    MQConsumer(const std::string& host, const std::string& queue, int concurrency);
    ~MQConsumer(){}
    /**
     * @brief 启动消费者协程
     * @param scheduler 用于运行消费者协程的调度器
     */
    void start(IOManager::ptr& scheduler);

private:
    /**
     * @brief 单个消费者协程的工作循环
     */
    void worker_coroutine();

    /**
     * @brief 处理消息执行SQL的函数
     */
    void executeMysql(const std::string& message_body);

    std::string m_queue;
    // 并发参数
    int m_concurrency; 
    // 连接地址
    std::string m_host;
    int m_port;
    std::string m_vhost;
    std::string m_user;
    std::string m_password;

};