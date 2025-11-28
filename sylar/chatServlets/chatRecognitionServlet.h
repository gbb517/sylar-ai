#pragma once 

#include "sylar/chatServer.h"
#include "sylar/http/servlet.h"

class ChatServer;

namespace http{

class ChatRecognitionServlet : public Servlet{
public:
    typedef std::shared_ptr<ChatRecognitionServlet> ptr;

    ChatRecognitionServlet(ChatServer* server);

    /**
     * @brief 处理获取用户语音输入请求
     */
    virtual int32_t handle(HttpRequest::ptr request,
                            HttpResponse::ptr response,
                            HttpSession::ptr session) override;
private:
    ChatServer* m_server;

};

}