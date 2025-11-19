#pragma once

#include <memory>
#include "sylar/chatServer.h"
#include "sylar/http/servlet.h"
#include "sylar/mutex.h"

class ChatServer;

namespace http{

class ChatLogoutServlet : public http::Servlet{
public:
    typedef std::shared_ptr<ChatLogoutServlet> ptr;
    typedef Mutex MutexType;

    explicit ChatLogoutServlet(ChatServer* server);

    /**
     * @brief 处理用户登出请求
     */
    int32_t handle(HttpRequest::ptr request,
                HttpResponse::ptr response,
                HttpSession::ptr session) override;

private:
    ChatServer* m_server;
};


}