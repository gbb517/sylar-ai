#pragma once 

#include "sylar/streams/socket_stream.h"
#include "email.h"
#include <sstream>

// 封装 SMTP 操作的返回结果
struct SmtpResult {
    typedef std::shared_ptr<SmtpResult> ptr;
    enum Result {
        OK = 0,         // 成功
        IO_ERROR = -1   // 网络读写错误
    };

    // 构造函数：包含错误码和描述信息
    SmtpResult(int r, const std::string& m)
        :result(r)
        ,msg(m) {
    }

    int result;      // 状态码 (0表示成功，>=400表示服务器返回的SMTP错误码)
    std::string msg; // 错误描述
};

/**
 * @brief SMTP 客户端类
 * @details 继承自 SocketStream， read/write 流式操作，
 *          底层自动处理普通 TCP 或 SSL 加密。
 */
class SmtpClient : public SocketStream {
public:
    typedef std::shared_ptr<SmtpClient> ptr;

    /**
     * @brief 创建一个 SMTP 客户端并连接服务器
     * @param host SMTP服务器地址 (如 "smtp.163.com")
     * @param port 端口 (通常 25 或 465)
     * @param ssl 是否使用 SSL 加密 (465端口通常需要 true)
     */
    static SmtpClient::ptr Create(const std::string& host, uint32_t port, bool ssl= false);

    /**
     * @brief 发送邮件的核心方法
     * @param email 邮件对象数据
     * @param timeout_ms 超时时间
     * @param debug 是否开启调试模式 (记录交互日志)
     */
    SmtpResult::ptr send(EMail::ptr email, int64_t timeout_ms = 1000, bool debug = false);

    // 获取交互日志 (用于调试)
    std::string getDebugInfo();
private:
    /**
     * @brief 执行一条 SMTP 指令并等待响应
     * @param cmd 指令字符串 (如 "AUTH LOGIN\r\n")
     */
    SmtpResult::ptr doCmd(const std::string& cmd, bool debug);
private:
    // 构造：内部使用 Create
    SmtpClient(Socket::ptr sock);
private:
    std::string m_host;      // 服务器域名
    std::stringstream m_ss;  // 调试日志缓存
    bool m_authed = false;   // 是否已完成身份验证
};
