#pragma once
#include "sylar/chatServer.h"
#include "sylar/http/servlet.h"

class ChatServer;

namespace http{

class ChatVerifyCodeServlet : public Servlet{
public:
    typedef std::shared_ptr<ChatVerifyCodeServlet> ptr;

    explicit ChatVerifyCodeServlet(ChatServer* chatsever);

    /**
     * @brief 发送验证码邮件，并存入reids
     */
    virtual int32_t handle(HttpRequest::ptr request,
                HttpResponse::ptr response,
                HttpSession::ptr session) override;
private:
    ChatServer* m_server;
};

}