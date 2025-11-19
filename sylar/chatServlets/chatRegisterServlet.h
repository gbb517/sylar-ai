#pragma once

#include "sylar/http/servlet.h"
#include "sylar/chatServer.h"
#include <memory>

class ChatServer;

namespace http{

class ChatRegisterServlet : public http::Servlet{
public:
    typedef std::shared_ptr<ChatRegisterServlet> ptr;

    explicit ChatRegisterServlet(ChatServer* server);

    /**
     * @brief 处理用户注册请求
     */
    int32_t handle(HttpRequest::ptr request,
        HttpResponse::ptr response,
        HttpSession::ptr session) override;
private:
    /**
     * @brief 将新用户信息插入数据库
     * @return 成功返回新用户的ID，如果用户已存在返回-1，其他错误返回-2
     */
    int insertUser(std::string& username, std::string& password);

    ChatServer* m_server;

};

}