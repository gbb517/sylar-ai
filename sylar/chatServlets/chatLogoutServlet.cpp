#include "chatLogoutServlet.h"
#include "sylar/util/json_util.h"
#include "sylar/db/mysql.h"
#include "sylar/log.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

http::ChatLogoutServlet::ChatLogoutServlet(ChatServer* server)
    : Servlet("ChatLogoutServlet"), m_server(server) {
}

int32_t http::ChatLogoutServlet::handle(HttpRequest::ptr request,
                                        HttpResponse::ptr response,
                                        HttpSession::ptr session){
    response->setHeader("Content-Type", "application/json");                 

    try{
        // 1. 从 Cookie 中获取认证凭证 (authorId)
        std::string authorid = request->getCookie("authorid");
        if (!authorid.empty()){
            // 2. 加锁清理会话状态
            int userId = -1;
            {
                MutexType::Lock lock(m_server->m_mutexForAuthorStore);
                // 查找会话信息
                auto it = m_server->m_authorStore.find(authorid);
                if(it != m_server->m_authorStore.end()){
                    int userId = it->second.user_id;
                    // 删除登录状态
                    m_server->m_authorStore.erase(it);
                    m_server->m_onlineUserIndex.erase(userId);
                    SYLAR_LOG_INFO(g_logger) << "User logged out. userId=" << userId 
                                         << ", authorId=" << authorid;
                }
            }
            /*
            优化：在退出后清理内存中的对话上下文，在历史会话加载中重新加载更新
            */
            if (userId != -1) {
                MutexType::Lock lock(m_server->m_mutexForChatInfomation);
                // 2. 从 m_chatInformation 中移除该用户的所有 AIHelper 实例
                m_server->m_chatInfomation.erase(userId);
                SYLAR_LOG_INFO(g_logger) << "Cleared in-memory chat sessions for userId=" << userId;
            }
        }

        // 3. 清理客户端的 Cookie
        // 通过发送一个同名、空值、且已立即过期的 Cookie 来实现
        response->setCookie("authorid", "", time(0) - 3600, "/");

        // 4. 构建并返回成功响应
        Json::Value successResp;
        successResp["success"] = true;
        successResp["message"] = "Logout successful";
        
        response->setStatus(HttpStatus::OK);
        response->setBody(JsonUtil::ToString(successResp));
        
        // 关闭连接
        response->setClose(true);
    } catch  (const std::exception& e) {
        SYLAR_LOG_ERROR(g_logger) << "Exception in ChatLogoutServlet: " << e.what();
        Json::Value failureResp;
        failureResp["status"] = "error";
        failureResp["message"] = e.what();
        
        response->setStatus(HttpStatus::INTERNAL_SERVER_ERROR); // 登出一般不应有Bad Request
        response->setBody(JsonUtil::ToString(failureResp));
        response->setClose(true);
    }
    return 0;
}

