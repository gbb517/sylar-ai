#pragma once

#include "sylar/http/servlet.h"
#include "sylar/chatServer.h"

class ChatServer;

namespace http{

class AIMenuServlet : public http::Servlet{
public:
    typedef std::shared_ptr<AIMenuServlet> ptr;

    /**
     * @brief 构造函数
     * @param server 指向主服务器对象的指针
     * @param template_path HTML模板文件的完整路径
     */
    explicit AIMenuServlet(ChatServer* server, const std::string& static_path);

    /**
     * @brief 处理获取菜单页面的请求
     */
    virtual int32_t handle(HttpRequest::ptr request,
                        HttpResponse::ptr response,
                        HttpSession::ptr session) override;
private:
    ChatServer* m_server;
    std::string m_templatePath;
    Servlet::ptr m_notFoundServlet; // 404 
};

}