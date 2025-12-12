#include "chatSessionsServlet.h"
#include "sylar/util/json_util.h"
#include "sylar/log.h"


static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

http::ChatSessionsServlet::ChatSessionsServlet(ChatServer* server)
    : Servlet("ChatSessionsServlet"), m_server(server){
}

int32_t http::ChatSessionsServlet::handle(HttpRequest::ptr request,
                                        HttpResponse::ptr response,
                                        HttpSession::ptr session){
    response->setHeader("Content-Type", "application/json");
    
    try{
        // 1. 用户认证 (通过 Cookie)
        std::string authorid = request->getCookie("authorid");
        if(authorid.empty()){
            throw std::runtime_error("Unauthorized: Missing authorId cookie.");
        }
        auto userinfo = m_server->getAuthorStore(authorid);
        if(!userinfo.isLoggedIn){
            throw std::runtime_error("Unauthorized: Invalid session.");
        }
        int userid = userinfo.user_id;

        // 2. 从服务器状态中获取该用户的所有对话 sessionId
        struct SessionInfo {
            std::string sid;
            std::string question;
            std::string modelType; 
        };
        std::vector<SessionInfo> sessionList;
        {
            // 直接访问 m_chatInformation 获取用户所有会话id
            MutexType::Lock lock(m_server->m_mutexForChatInfomation);
            // 防止在 sessionsIdsMap 中获取，保证数据一致性
            auto it = m_server->m_chatInfomation.find(userid);
            if(it == m_server->m_chatInfomation.end() || it->second.empty()){
                lock.unlock();
                // 内存中没有数据，尝试从数据库加载
                m_server->loadSessionsFromDB(userid);
                SYLAR_LOG_INFO(g_logger) << "Memory cache miss for user " << userid << ", try loading from DB (Not Implemented yet)";
                lock.lock(); // 重新加锁
                // 重新获取信息
                it = m_server->m_chatInfomation.find(userid); 
            }
            if(it != m_server->m_chatInfomation.end()){
                for(const auto& session : it->second){
                    std::string sid = session.first;
                    auto aihelper = session.second;
                    std::string firstQuestion = aihelper->getMessages().front().first;
                    std::string modelType = aihelper->getModelType();
                    // std::string modelType = "1"; // 默认模型类型，因为DB中未存储模型类型
                    sessionList.push_back({sid, firstQuestion, modelType});
                }
                
            }
        }

        // 3. 构建成功响应
        Json::Value successResp;
        successResp["success"] = true;
        Json::Value sessionArray(Json::arrayValue);
        for(const auto& session : sessionList){
            Json::Value s;
            s["sessionId"] = session.sid;
            // s["name"] = "会话 " + sid; 
            s["name"] = session.question;
            s["modelType"] = session.modelType;
            SYLAR_LOG_INFO(g_logger) << "Switch session: " << session.sid << " , name: " << session.question << " , modelType: " << session.modelType;
            sessionArray.append(s);
        }
        successResp["sessions"] = sessionArray;
        response->setStatus(HttpStatus::OK);
        response->setBody(JsonUtil::ToString(successResp));
    } catch (const std::exception& e) {
        // 统一异常处理
        SYLAR_LOG_ERROR(g_logger) << "Exception in ChatSessionsServlet: " << e.what();
        Json::Value failureResp;
        failureResp["status"] = "error";
        failureResp["message"] = e.what();
        
        if (std::string(e.what()).find("Unauthorized") != std::string::npos) {
            response->setStatus(HttpStatus::UNAUTHORIZED);
        } else {
            response->setStatus(HttpStatus::INTERNAL_SERVER_ERROR);
        }
        
        response->setBody(JsonUtil::ToString(failureResp));
        response->setClose(true);
    }
    return 0;
}
