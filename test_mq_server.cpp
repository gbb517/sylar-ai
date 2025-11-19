#include <SimpleAmqpClient/SimpleAmqpClient.h>
#include <iostream>

int main() {
    try {
        // 创建连接
        AmqpClient::Channel::ptr_t channel = AmqpClient::Channel::Create("localhost");

        // 声明队列
        std::string queue_name = "hello";
        channel->DeclareQueue(queue_name, false, true, false, false);

        // 创建生产者消息
        std::string message = "Hello World!";
        AmqpClient::BasicMessage::ptr_t msg = AmqpClient::BasicMessage::Create(message);
        std::cout << "=== produce message: " << message << std::endl;

        // 发送消息
        while (true) {
            channel->BasicPublish("", queue_name, msg);
            std::cout << "=== Sent " << message << std::endl;
            usleep(200 * 1000);
        }
        
    } catch (const std::exception &e) {
        std::cerr << e.what() << std::endl;
        return 1;
    }

    return 0;
}