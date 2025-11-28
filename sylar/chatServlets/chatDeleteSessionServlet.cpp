#include "chatDeleteSessionServlet.h"
#include "sylar/log.h"
#include "sylar/util.h"
#include "sylar/aiutil/aiHelper.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

http::ChatDeleteSessionServlet::ChatDeleteSessionServlet(ChatServer* server)
    : Servlet("ChatDeleteSessionServlet"), m_server(server){
}

int32_t http::ChatDeleteSessionServlet::handle(HttpRequest::ptr request,
                                            HttpResponse::ptr response,
                                            HttpSession::ptr session){
    response->setHeader("Content-Type", "application/json");
    
    try{
        // 1. 用户状态认证
        std::string authorid = request->getCookie("authorid");
        if (authorid.empty()) {
            throw std::runtime_error("Unauthorized: Missing authorId cookie.");
        }
        ChatServer::UserAuthorInfo userinfo = m_server->getAuthorStore(authorid);
        if (!userinfo.isLoggedIn) {
            throw std::runtime_error("Unauthorized: Invalid session.");
        }
        int userid = userinfo.user_id;
        std::string username = userinfo.username;

        // 2. 解析请求体获取 sessionId
        std::string sessionId;
        std::string body = request->getBody();
        if (!body.empty()) {
            Json::Value body_json;
            if (JsonUtil::FromString(body_json, body)) {
                sessionId = JsonUtil::GetString(body_json, "sessionId");
            }
        }
        if (sessionId.empty()) {
            throw std::invalid_argument("'sessionId' is required.");
        }
        SYLAR_LOG_INFO(g_logger) << "Request to delete session: userId=" << userid 
                                 << ", sessionId=" << sessionId;

        // 3. 发送删除消息--删除 m_chatInfomation
        {
            MutexType::Lock lock(m_server->m_mutexForChatInfomation);
            auto delete_session = m_server->m_chatInfomation[userid].find(sessionId);
            if(delete_session == m_server->m_chatInfomation[userid].end()){
                SYLAR_LOG_INFO(g_logger) << "m_chatInfomation error: Not found session to delete!";
                // throw std::invalid_argument("m_chatInfomation error: 'sessionId' is required.");
            }
            m_server->m_chatInfomation[userid].erase(delete_session);
        }

        // 发送消息
        AIHelper::pushDeleteMessageToMysql(userid, sessionId);

        // 4. 构建成功响应
        Json::Value successResp;
        successResp["success"] = true;
        successResp["message"] = "Session deleted successfully";
        successResp["sessionId"] = sessionId;

        response->setStatus(HttpStatus::OK);
        response->setBody(JsonUtil::ToString(successResp));
    } catch (const std::exception& e) {
        SYLAR_LOG_ERROR(g_logger) << "Exception in ChatDeleteSessionServlet: " << e.what();
        
        Json::Value failureResp;
        failureResp["success"] = false;
        failureResp["message"] = e.what();

        if (dynamic_cast<const std::invalid_argument*>(&e)) {
            response->setStatus(HttpStatus::BAD_REQUEST);
        } else if (dynamic_cast<const std::runtime_error*>(&e) && std::string(e.what()).find("Unauthorized") != std::string::npos) {
            response->setStatus(HttpStatus::UNAUTHORIZED);
        } else {
            response->setStatus(HttpStatus::INTERNAL_SERVER_ERROR);
        }
        response->setBody(JsonUtil::ToString(failureResp));
        response->setClose(true);
    }
    return 0;
}