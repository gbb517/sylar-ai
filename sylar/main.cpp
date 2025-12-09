#include "sylar/sylar.h"
#include "sylar/chatServer.h"
#include "sylar/mq/MQConsumer.h"
#include "sylar/db/fox_thread.h"
#include <string>

static Logger::ptr g_logger = SYLAR_LOG_ROOT();
IOManager::ptr worker;
static ConfigVar<int>::ptr g_server_port = Config::Lookup<int>("chatserver.port", 8881, "ChatServer Port");
static std::string mq_host = Config::Lookup<std::string>("mq.host", "localhost", "RabbitMQ Host")->getValue();
static std::string mq_queue = Config::Lookup<std::string>("mq.queue_name", "sql_queue", "SQL Queue Name")->getValue();
void run_server(){
    SYLAR_LOG_INFO(g_logger) << "Server main coroutine starts.";

    // 1. 获取服务器端口配置
    std::string serverName = "ChatServer";

    // 2. 创建服务器实例(4个业务线程 1个accept)
    ChatServer::ptr server(new ChatServer(worker.get(), IOManager::GetThis()));
    // 3. 绑定地址
    auto addr = Address::LookupAnyIPAddress("0.0.0.0:" + std::to_string(g_server_port->getValue()));
    if (!server->bind(addr)) {
        SYLAR_LOG_ERROR(g_logger) << "Failed to bind address: " << *addr;
        return;
    }

    // 4. 服务器初始化
    server->initialize();
    // 5. 启动服务器 accept接收客户端
    server->start();

    SYLAR_LOG_INFO(g_logger) <<"Server started successfully";
}

int main(int argc, char** argv){
    // 1. 初始化sylar框架 (日志、配置)
    EnvMgr::GetInstance()->init(argc, argv);
    Config::LoadFromConfDir(EnvMgr::GetInstance()->getConfigPath());

    g_logger->addAppender(FileLogAppender::ptr(new FileLogAppender("./aichat_log.txt")));

    // FoxThread 初始化
    FoxThreadMgr::GetInstance()->init();
    FoxThreadMgr::GetInstance()->start();

    // 2. 创建 IOManager, 用于accept 和 io业务逻辑
    IOManager iom(1);
    worker.reset(new IOManager(8, false));

    // 3. 初始化消费者
    IOManager::ptr mqiom(new IOManager(2, false));
    // int mq_consumer_threads = Config::Lookup<int>("mq.consumer_threads", 2, "MQ Consumer Threads")->getValue();
    MQConsumer::ptr mq_consumer = std::make_shared<MQConsumer>(mq_host, mq_queue, 1);
    mq_consumer->start(mqiom);

    // 4. 调度服务器主运行协程
    iom.schedule(run_server);

    SYLAR_LOG_INFO(g_logger) << "ChatServer is running. Press Ctrl+C to exit.";

    iom.stop(); 
    return 0;
}

