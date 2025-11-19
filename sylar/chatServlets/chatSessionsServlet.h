/*
    获取当前已登录用户的所有对话会话列表
*/

#pragma once
#include "sylar/http/servlet.h"
#include "sylar/chatServer.h"
#include "sylar/mutex.h"

class ChatServer;

namespace http{

class ChatSessionsServlet : public http::Servlet{
public:
    typedef std::shared_ptr<ChatSessionsServlet> ptr;
    typedef Mutex MutexType;

    explicit ChatSessionsServlet(ChatServer* server);

    /**
     * @brief 处理获取用户所有对话会话列表的请求
     */
    virtual int32_t handle(HttpRequest::ptr request,
        HttpResponse::ptr response,
        HttpSession::ptr session) override;

private:
    ChatServer* m_server;

};


}
