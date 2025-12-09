#include "smtp.h"
#include "sylar/log.h"
#include "sylar/util/hash_util.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

// 构造函数：初始化父类 SocketStream
SmtpClient::SmtpClient(Socket::ptr sock)
    : SocketStream(sock) {
}

// 创建对象、解析地址、建立连接、处理握手
SmtpClient::ptr SmtpClient::Create(const std::string& host, uint32_t port, bool ssl) {
    // 1. 域名解析 (DNS lookup)
    IPAddress::ptr addr = Address::LookupAnyIPAddress(host);
    if(!addr) {
        SYLAR_LOG_ERROR(g_logger) << "invalid smtp server: " << host << ":" << port
            << " ssl=" << ssl;
        return nullptr;
    }
    addr->setPort(port);

    // 2. 创建 Socket (普通 TCP 或 SSL TCP)
    Socket::ptr sock;
    if(ssl) {
        sock = SSLSocket::CreateTCP(addr);
    } else {
        sock = Socket::CreateTCP(addr);
    }

    // 3. 建立连接
    if(!sock->connect(addr)) {
        SYLAR_LOG_ERROR(g_logger) << "connect smtp server: " << host << ":" << port
            << " ssl=" << ssl << " fail";
        return nullptr;
    }

    // 4. 读取服务器的初始欢迎语
    // SMTP 协议规定连接建立后，服务器会先发送 "220 Service ready"
    std::string buf;
    buf.resize(1024);

    SmtpClient::ptr rt(new SmtpClient(sock));
    int len = rt->read(&buf[0], buf.size()); // 读数据
    if(len <= 0) {
        return nullptr;
    }
    buf.resize(len);
    
    // 检查状态码是否为 220
    if(TypeUtil::Atoi(buf) != 220) {
        return nullptr;
    }
    rt->m_host = host;
    return rt;
}

// 执行底层指令交互：Write Command -> Read Response -> Check Code
SmtpResult::ptr SmtpClient::doCmd(const std::string& cmd, bool debug) {
    // 1. 发送指令
    if(writeFixSize(cmd.c_str(), cmd.size()) <= 0) {
        return std::make_shared<SmtpResult>(SmtpResult::IO_ERROR, "write io error");
    }
    
    // 2. 读取响应
    std::string buf;
    buf.resize(4096);
    auto len = read(&buf[0], buf.size());
    if(len <= 0) {
        return std::make_shared<SmtpResult>(SmtpResult::IO_ERROR, "read io error");
    }
    buf.resize(len);
    
    // 记录调试信息
    if(debug) {
        m_ss << "C: " << cmd;
        m_ss << "S: " << buf;
    }

    // 3. 解析状态码
    // SMTP 响应格式如 "250 OK"，前3位是数字
    int code = TypeUtil::Atoi(buf);
    
    // 400 以上通常代表临时错误或永久错误
    if(code >= 400) {
        return std::make_shared<SmtpResult>(code,
                replace(buf.substr(buf.find(' ') + 1), "\r\n", ""));
    }
    return nullptr; // 返回 null 代表成功
}

// 核心发送逻辑
SmtpResult::ptr SmtpClient::send(EMail::ptr email, int64_t timeout_ms, bool debug) {
    // 定义宏：执行指令并检查错误，有错直接返回
#define DO_CMD() \
    result = doCmd(cmd, debug); \
    if(result) {\
        return result; \
    }

    // 设置 Socket 超时
    Socket::ptr sock = getSocket();
    if(sock) {
        sock->setRecvTimeout(timeout_ms);
        sock->setSendTimeout(timeout_ms);
    }

    SmtpResult::ptr result;
    
    // Step 1: HELO 握手
    std::string cmd = "HELO " + m_host + "\r\n";
    DO_CMD();

    // Step 2: 身份认证 (AUTH LOGIN)
    // 如果尚未认证且邮件包含发件人信息
    if(!m_authed && !email->getFromEMailAddress().empty()) {
        cmd = "AUTH LOGIN\r\n";
        DO_CMD();
        
        // 发送 Base64 编码的用户名 
        cmd = base64encode(email->getFromEMailAddress()) + "\r\n";
        DO_CMD();
        
        // 发送 Base64 编码的授权码
        cmd = base64encode(email->getFromEMailPasswd()) + "\r\n";
        DO_CMD();

        m_authed = true;
    }

    // Step 3: 设置发件人 (MAIL FROM)
    cmd = "MAIL FROM: <" + email->getFromEMailAddress() + ">\r\n";
    DO_CMD();

    // Step 4: 设置收件人 (RCPT TO)
    // 使用 set 去重，收集所有收件人、抄送、密送
    std::set<std::string> targets;
#define XX(fun) \
    for(auto& i : email->fun()) { \
        targets.insert(i); \
    } 
    XX(getToEMailAddress);
    XX(getCcEMailAddress);
    XX(getBccEMailAddress);
#undef XX
    
    // 循环发送 RCPT TO 指令
    for(auto& i : targets) {
        cmd = "RCPT TO: <" + i + ">\r\n";
        DO_CMD();
    }

    // Step 5: 开始发送数据内容 (DATA)
    cmd = "DATA\r\n";
    DO_CMD();

    // --- 构建 MIME 格式的邮件体 ---
    auto& entitys = email->getEntitys(); // 获取附件列表

    std::stringstream ss;
    // 拼接 Header: From, To
    ss << "From: <" << email->getFromEMailAddress() << ">\r\n"
       << "To: ";
    
    // 宏：拼接地址列表
#define XX(fun) \
        do {\
            auto& v = email->fun(); \
            for(size_t i = 0; i < v.size(); ++i) {\
                if(i) {\
                    ss << ","; \
                } \
                ss << "<" << v[i] << ">"; \
            } \
            if(!v.empty()) { \
                ss << "\r\n"; \
            } \
        } while(0);
    XX(getToEMailAddress);
    
    // 拼接 Header: Cc
    if(!email->getCcEMailAddress().empty()) {
        ss << "Cc: ";
        XX(getCcEMailAddress);
    }
    
    // 拼接 Header: Subject
    ss << "Subject: " << email->getTitle() << "\r\n";
    
    // 处理 MIME 分隔符 (Boundary) - 如果有附件
    std::string boundary;
    if(!entitys.empty()) {
        boundary = random_string(16); // 生成随机分隔符
        ss << "Content-Type: multipart/mixed;boundary="
           << boundary << "\r\n";
    }
    
    ss << "MIME-Version: 1.0\r\n"; // MIME 版本
    
    // 正文部分
    if(!boundary.empty()) {
        ss << "\r\n--" << boundary << "\r\n";
    }
    // 默认使用 HTML 格式发送正文
    ss << "Content-Type: text/html;charset=\"utf-8\"\r\n"
       << "\r\n"
       << email->getBody() << "\r\n";

    // 附件部分
    for(auto& i : entitys) {
        ss << "\r\n--" << boundary << "\r\n";
        ss << i->toString(); // 调用附件的 toString 获取 Header+Base64Data
    }
    
    // 结尾
    if(!boundary.empty()) {
        ss << "\r\n--" << boundary << "--\r\n"; // 结束分隔符
    }
    ss << "\r\n.\r\n"; // SMTP 协议规定的结束标记：单独一行的 "."

    // 发送整个邮件体
    cmd = ss.str();
    DO_CMD();

#undef XX
#undef DO_CMD
    return std::make_shared<SmtpResult>(0, "ok");
}

std::string SmtpClient::getDebugInfo() {
    return m_ss.str();
}