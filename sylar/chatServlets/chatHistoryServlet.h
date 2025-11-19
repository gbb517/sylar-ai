#pragma once

#include "sylar/chatServer.h"
#include "sylar/http/servlet.h"
#include "sylar/mutex.h"

class ChatServer;

namespace http{

class ChatHistoryServlet : public http::Servlet{
public:
    typedef std::shared_ptr<ChatHistoryServlet> ptr;
    typedef Mutex MutexType;

    explicit ChatHistoryServlet(ChatServer* server);

    /**
     * @brief 处理获取一个模型对话聊天历史的请求
     */
    virtual int32_t handle(HttpRequest::ptr request,
        HttpResponse::ptr response,
        HttpSession::ptr session) override;
private:
    ChatServer* m_server;
};

}