/*
    聊天界面
*/
#pragma once
#include "sylar/http/servlet.h"
#include "sylar/chatServer.h"

class ChatServer;

namespace http{

class ChatServlet: public http::Servlet{
public:
    typedef std::shared_ptr<ChatServlet> ptr;

    /**
     * @brief 构造函数
     * @param server 指向主服务器对象的指针
     * @param static_path 静态资源根目录
     */
    explicit ChatServlet(ChatServer* server, const std::string& static_path);

    /**
     * @brief 处理主聊天页面的请求
     */
    virtual int32_t handle(HttpRequest::ptr request,
                           HttpResponse::ptr response,
                           HttpSession::ptr session) override;
private:
    ChatServer* m_server;
    std::string m_filePath;
};

}
