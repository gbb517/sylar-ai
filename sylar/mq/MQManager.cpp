#include "MQManager.h"

MQManager::MQManager(size_t poolSize)
    : m_poolSize(poolSize), m_counter(0){
    // 创建MQ连接对象
    for(size_t i = 0; i < m_poolSize; i++){
        auto conn = std::make_shared<MQConn>();
        // Create
        conn->m_channel = AmqpClient::Channel::Create("127.0.0.1", 5672, "guest", "guest", "/");

        m_pool_.push_back(conn);
    }
}

void MQManager::publish(const std::string& queue, const std::string& msg){
    size_t index = m_counter.fetch_add(1) % m_poolSize; // 原子+1
    auto& conn = m_pool_[index]; // 获取连接对象

    MQConn::MutexType::Lock lock(conn->m_mtx);
    // 创建并发布消息
    auto message = AmqpClient::BasicMessage::Create(msg);
    conn->m_channel->BasicPublish("", queue, message);
}

void RabbitMQThreadPool::start(){
    for(int i = 0; i < m_threadNum; i++){
        m_workers.emplace_back(new Thread(std::bind(&RabbitMQThreadPool::worker, this, i), "rabbitmq_worker_" + std::to_string(i)));
    }
} 

void RabbitMQThreadPool::shutdown(){
    m_stop = true;
    for(auto& t : m_workers){
        t->join();
    }
}

void RabbitMQThreadPool::worker(int id){
    try{
        // 创建一个新的独立通道用于消费消息
        auto channel = AmqpClient::Channel::Create(m_rabbitmqHost, 5672, "gueat", "guest", "/");
        // 声明队列
        channel->DeclareQueue(m_queueName, false, true, false, false);
        // 设置消费者
        std::string consumer = channel->BasicConsume(m_queueName, "", true, false, false, 1);
        
        channel->BasicQos(consumer, 1);

        while(!m_stop){
            // 尝试获取消息
            AmqpClient::Envelope::ptr_t envelope;
            if(channel->BasicConsumeMessage(consumer, envelope, 500)){ // 500ms
                std::string message = envelope->Message()->Body();
                // 调用处理函数处理消息
                m_handler(message);
                // 确认消息
                channel->BasicAck(envelope);
            }
        }

        channel->BasicCancel(consumer);
    }catch(const std::exception& e){
        std::cerr << "Thread " << id << " exception: " << e.what() << std::endl;
    }
}