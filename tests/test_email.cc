#include "sylar/email/email.h"
#include "sylar/email/smtp.h"
#include <random> // 引入随机数库

std::string generateVerifyCode() {
    // 使用 C++11 随机数生成器
    std::random_device rd;  // 用于获取随机数种子
    std::mt19937 gen(rd()); // 标准 mersenne_twister_engine
    std::uniform_int_distribution<> dis(100000, 999999); // 范围 [100000, 999999]
    
    return std::to_string(dis(gen));
}

void test() {
    std::string code = generateVerifyCode();
    std::cout << "Generated Code: " << code << std::endl; // 本地打印一下，方便核对

    // 构建邮件正文 (HTML 格式)
    std::stringstream ss;
    ss << "<html><body>"
       << "<h2>【AI Chat】注册验证</h2>"
       << "<p>亲爱的用户：</p>"
       << "<p>您好！您正在进行邮箱验证，本次请求的验证码为：</p>"
       << "<p style='font-size: 24px; color: #0046aa; font-weight: bold;'>" << code << "</p>"
       << "<p>验证码有效期为 3 分钟，请勿泄露给他人。</p>"
       << "<br>"
       << "<p style='color: gray; font-size: 12px;'>此为系统自动发送，请勿回复。</p>"
       << "</body></html>";

    std::string email_body = ss.str();

    EMail::ptr email = EMail::Create(
            "gaobk@foxmail.com", "azrcsbcqphmwbcea",
            "【AI Chat】您的注册验证码", email_body, {"747603624@qq.com"});
    std::cout << "Create OK" << std::endl;
    // EMailEntity::ptr entity = EMailEntity::CreateAttach("/home/gbk/sylar/sylar/sylar.h");
    // if(entity) {
    //     email->addEntity(entity);
    // }

    // entity = EMailEntity::CreateAttach("sylar/address.cc");
    // if(entity) {
    //     email->addEntity(entity);
    // }
    std::cout << "Entity complete" << std::endl;
    auto client = SmtpClient::Create("smtp.qq.com", 465, true);
    if(!client) {
        std::cout << "connect smtp.qq.com:25 fail" << std::endl;
        return;
    }

    auto result = client->send(email, 5000, true);
    std::cout << "result=" << result->result << " msg=" << result->msg << std::endl;
    std::cout << client->getDebugInfo() << std::endl;
    //result = client->send(email, true);
    //std::cout << "result=" << result->result << " msg=" << result->msg << std::endl;
    //std::cout << client->getDebugInfo() << std::endl;
}

int main(int argc, char** argv) {
    IOManager iom(1);
    iom.schedule(test);
    iom.stop();
    return 0;
}