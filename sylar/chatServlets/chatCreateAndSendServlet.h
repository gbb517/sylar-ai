/*
点击“新对话”按钮并直接提问的场景
*/
#pragma once
#include "sylar/chatServer.h"
#include "sylar/http/servlet.h"
#include "sylar/mutex.h"

class ChatServer;

namespace http{

class ChatCreateAndSendServlet : public http::Servlet{
public:
    typedef std::shared_ptr<ChatCreateAndSendServlet> ptr;
    typedef Mutex MutexType;

    explicit ChatCreateAndSendServlet(ChatServer* server);

    /**
     * @brief 处理创建新会话并发送第一条消息的请求
     */
    virtual int32_t handle(HttpRequest::ptr request,
                           HttpResponse::ptr response,
                           HttpSession::ptr session) override;
private:
    ChatServer* m_server;
};


}