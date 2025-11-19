#pragma once

#include "sylar/http/servlet.h"
#include "sylar/db/mysql.h"
#include "sylar/chatServer.h"
#include "sylar/mutex.h"
#include "sylar/util/json_util.h"

class ChatServer;

namespace http{

class ChatLoginServlet : public http::Servlet{
public:
    typedef std::shared_ptr<ChatLoginServlet> ptr;
    typedef Mutex MutexType;

    /**
     * @brief 构造函数
     * @param server 指向主服务器对象的指针
     */
    explicit ChatLoginServlet(ChatServer* server);

    /**
     * @brief Servlet 核心处理函数
     */
    int32_t handle(http::HttpRequest::ptr request,
        http::HttpResponse::ptr response,
        http::HttpSession::ptr session) override;

private:
    /**
     * @brief 查询数据库验证用户凭证
     * @return 成功返回用户ID，失败返回-1
     */
    int queryUserId(std::string& username, std::string& password);
    
    ChatServer* m_server;
};


}