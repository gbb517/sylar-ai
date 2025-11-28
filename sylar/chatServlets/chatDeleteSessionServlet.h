/*
点击删除按钮并删除对应数据库（发送mq））的场景
*/
#pragma once
#include "sylar/chatServer.h"
#include "sylar/mutex.h"
#include "sylar/http/servlet.h"

class ChatServer;

namespace http{

class ChatDeleteSessionServlet : public Servlet{
public:
    typedef std::shared_ptr<ChatDeleteSessionServlet> ptr;
    typedef Mutex MutexType;

    explicit ChatDeleteSessionServlet(ChatServer* server);

    /**
     * @brief 处理删除会话并发送mq消息
     */
    virtual int32_t handle(HttpRequest::ptr request,
                    HttpResponse::ptr response,
                    HttpSession::ptr session) override;
private:
    ChatServer* m_server;
};


}