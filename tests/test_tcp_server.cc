/**
 * @file test_tcp_server.cc
 * @brief TcpServer类测试
 * @version 0.1
 * @date 2021-09-18
 */
#include "sylar/sylar.h"

static Logger::ptr g_logger = SYLAR_LOG_ROOT();

/**
 * @brief 自定义TcpServer类，重载handleClient方法
 */
class MyTcpServer : public TcpServer {
protected:
    virtual void handleClient(Socket::ptr client) override;
};

void MyTcpServer::handleClient(Socket::ptr client) {
    SYLAR_LOG_INFO(g_logger) << "new client: " << client->toString();
    std::string buf(4096, 0);
    
    while(client->isConnected()) {  // 检查客户端是否关闭
        int ret = client->recv(&buf[0], buf.length());
        
        if (ret <= 0) {
            if (ret == 0) {
                SYLAR_LOG_INFO(g_logger) << "client closed connection";
            }
            break;
        }
        
        // 处理有效数据
        std::string actual_data(buf, 0, ret);
        SYLAR_LOG_INFO(g_logger) << client->toString() << "recv: " << actual_data;
    }
    
    client->close();
}

void run() {
    TcpServer::ptr server(new MyTcpServer); // 内部依赖shared_from_this()，所以必须以智能指针形式创建对象
    auto addr = Address::LookupAny("0.0.0.0:12345");
    SYLAR_ASSERT(addr);
    std::vector<Address::ptr> addrs;
    addrs.push_back(addr);

    std::vector<Address::ptr> fails;
    while(!server->bind(addrs, fails)) {
        sleep(2);
    }
    
    SYLAR_LOG_INFO(g_logger) << "bind success, " << server->toString();

    server->start();
}

int main(int argc, char *argv[]) {
    EnvMgr::GetInstance()->init(argc, argv);
    Config::LoadFromConfDir(EnvMgr::GetInstance()->getConfigPath());

    IOManager iom(2);
    iom.schedule(&run);

    return 0;
}