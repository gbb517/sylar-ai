#pragma once

#include <memory>
#include "sylar/http/servlet.h"
#include "sylar/mutex.h"
#include "sylar/chatServer.h"

class ChatServer;

namespace http{

    
class ChatSendServlet : public http::Servlet{
public:
    typedef std::shared_ptr<ChatSendServlet> ptr;
    typedef Mutex MutexType;

    /**
     * @brief 构造函数
     * @param server 指向主服务器对象的指针，用于访问共享资源
     */
    explicit ChatSendServlet(ChatServer* server);

    /**
     * @brief Servlet 的核心处理函数
     * @param request HTTP请求对象
     * @param response HTTP响应对象
     * @param session HTTP会话对象
     * @return 0 表示成功
     */
    int32_t handle(http::HttpRequest::ptr request,
                    http::HttpResponse::ptr response,
                    http::HttpSession::ptr session) override;

private:
    ChatServer* m_server;
};
}

