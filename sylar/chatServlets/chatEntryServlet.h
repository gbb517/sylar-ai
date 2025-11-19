#pragma once 
#include "sylar/http/servlet.h"

class NotFoundServlet;

namespace http{

class ChatEntryServlet : public http::Servlet{
public:
    typedef std::shared_ptr<ChatEntryServlet> ptr;
    
    explicit ChatEntryServlet(const std::string& static_path);

    /**
     * @brief 处理入口页面的请求
     */
    virtual int32_t handle(HttpRequest::ptr request,
                           HttpResponse::ptr response,
                           HttpSession::ptr session) override;
private:
    // 无需chatserver
    std::string m_filePath;    
};

}
