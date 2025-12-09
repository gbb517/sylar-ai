#include "aiEmail.h"
#include "sylar/email/smtp.h"
#include "sylar/email/email.h"
#include "sylar/config.h"
#include "sylar/log.h"
#include <sstream>

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

// 发件人邮箱 (你的 Foxmail/QQ)
static ConfigVar<std::string>::ptr g_email_user =
    Config::Lookup("email.user", std::string("gaobk@foxmail.com"), "email sender user");

// 授权码 (不是登录密码)
static ConfigVar<std::string>::ptr g_email_passwd =
    Config::Lookup("email.passwd", std::string("azrcsbcqphmwbcea"), "email sender password");

// SMTP 服务器地址
static ConfigVar<std::string>::ptr g_smtp_host =
    Config::Lookup("email.host", std::string("smtp.qq.com"), "smtp host");

// SMTP 端口 (SSL通常为465)
static ConfigVar<int>::ptr g_smtp_port =
    Config::Lookup("email.port", (int)465, "smtp port");

bool AIEmail::SendVerifyCode(const std::string& to_email, const std::string& code) {
    std::string user = g_email_user->getValue();
    std::string passwd = g_email_passwd->getValue();
    std::string host = g_smtp_host->getValue();
    int port = g_smtp_port->getValue();

    // 1. 构建 HTML 正文
    std::stringstream ss;
    ss << "<html><body>"
       << "<div style='border: 1px solid #ccc; padding: 20px; max-width: 600px;'>"
       << "  <h2 style='color: #333;'>【AI Chat】注册验证</h2>"
       << "  <p>亲爱的用户：</p>"
       << "  <p>您好！您正在进行账号注册，本次请求的验证码为：</p>"
       << "  <p style='font-size: 32px; color: #0056b3; font-weight: bold; letter-spacing: 2px;'>" 
       << code << "</p>"
       << "  <p>验证码有效期为 <strong>3 分钟</strong>，请尽快完成验证。</p>"
       << "  <hr style='border: none; border-top: 1px solid #eee;' />"
       << "  <p style='color: #999; font-size: 12px;'>此邮件由系统自动发送，请勿回复。</p>"
       << "</div>"
       << "</body></html>";

    // 2. 创建邮件对象
    EMail::ptr email = EMail::Create(
        user, passwd,           // 发件人信息
        "【AI Chat】您的注册验证码", // 标题
        ss.str(),               // 正文
        {to_email}              // 收件人
    );

    // 3. 创建客户端并发送
    SmtpClient::ptr client = SmtpClient::Create(host, port, true);
    if (!client) {
        SYLAR_LOG_ERROR(g_logger) << "Connect SMTP server failed: " << host << ":" << port;
        return false;
    }

    // 设置超时 5s，开启 debug 日志以便排查
    auto result = client->send(email, 5000, true);
    
    if (result && result->result == 0) {
        SYLAR_LOG_INFO(g_logger) << "Send verify code to [" << to_email << "] success.";
        return true;
    } else {
        SYLAR_LOG_ERROR(g_logger) << "Send verify code fail: " << (result ? result->msg : "unknown")
                                  << " DebugInfo: " << client->getDebugInfo();
        return false;
    }
}
