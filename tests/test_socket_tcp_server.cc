/**
 * @file test_socket.cc
 * @brief 测试Socket类，tcp服务器
 * @version 0.1
 * @date 2021-09-18
 */
#include <sylar/sylar.h>

static Logger::ptr g_logger = SYLAR_LOG_ROOT();

void test_tcp_server() {
    int ret;
    // 监听所有可用的网络接口（网卡）上的指定端口
    auto addr = Address::LookupAnyIPAddress("0.0.0.0:12345");
    SYLAR_ASSERT(addr);

    auto socket = Socket::CreateTCPSocket();
    SYLAR_ASSERT(socket);

    ret = socket->bind(addr);
    SYLAR_ASSERT(ret);
    
    SYLAR_LOG_INFO(g_logger) << "bind success";

    ret = socket->listen();
    SYLAR_ASSERT(ret);

    SYLAR_LOG_INFO(g_logger) << socket->toString() ;
    SYLAR_LOG_INFO(g_logger) << "listening...";

    while(1) {
        auto client = socket->accept();
        SYLAR_ASSERT(client);
        SYLAR_LOG_INFO(g_logger) << "new client: " << client->toString();
        client->send("hello world", strlen("hello world"));
        client->close();
    }
}

int main(int argc, char *argv[]) {
    EnvMgr::GetInstance()->init(argc, argv);
    Config::LoadFromConfDir(EnvMgr::GetInstance()->getConfigPath());

    IOManager iom(2);
    iom.schedule(&test_tcp_server);

    return 0;
}