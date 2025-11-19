#include <SimpleAmqpClient/SimpleAmqpClient.h>
#include <iostream>

int main() {
    try {
        // 创建连接
        AmqpClient::Channel::ptr_t channel = AmqpClient::Channel::Create("localhost");

        // 声明队列
        std::string queue_name = "hello";
        channel->DeclareQueue(queue_name, false, true, false, false);

        // 消费者标记
        std::string consumer_tag = channel->BasicConsume(queue_name, "");

        std::cout << " [*] Waiting for messages. To exit press CTRL+C" << std::endl;

        while (true) {
            AmqpClient::Envelope::ptr_t envelope = channel->BasicConsumeMessage(consumer_tag);
            std::string message_body = envelope->Message()->Body();
            std::cout << "=== Received " << message_body << std::endl;
            usleep(10 * 1000);
        }
    } catch (const std::exception &e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}