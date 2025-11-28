#include "chatHistoryServlet.h"
#include "sylar/util/json_util.h"
#include "sylar/log.h"
#include "sylar/aiutil/aiHelper.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

http::ChatHistoryServlet::ChatHistoryServlet(ChatServer* server)
    : Servlet("ChatHistoryServlet"), m_server(server){}

int32_t http::ChatHistoryServlet::handle(HttpRequest::ptr request,
                                            HttpResponse::ptr response,
                                            HttpSession::ptr session) {
    response->setHeader("Content-Type", "application/json");
    
    try{
        // 1. 用户认证 (通过 Cookie)
        std::string authorId = request->getCookie("authorid");
        if (authorId.empty()) {
            throw std::runtime_error("Unauthorized: Missing authorId cookie.");
        }
        auto userinfo = m_server->getAuthorStore(authorId);
        if(!userinfo.isLoggedIn){
            throw std::runtime_error("Unauthorized: Invalid session.");
        }
        int userid = userinfo.user_id;

        // 2. 获取当前模型对话的sessinid（请求体）
        std::string sessionid;
        std::string body = request->getBody();
        if (!body.empty()) {
            Json::Value body_json;
            if (JsonUtil::FromString(body_json, body)) {
                sessionid = JsonUtil::GetString(body_json, "sessionId");
            }
        }
        if (sessionid.empty()) {
            throw std::invalid_argument("'sessionId' is required in body.");
        }

        // 3. 获取或加载 AIHelper 
        AIHelper::ptr aiHelper;
        {
            MutexType::Lock lock(m_server->m_mutexForChatInfomation);
            auto& userSessions = m_server->m_chatInfomation[userid];
            auto it = userSessions.find(sessionid);
            if(it != userSessions.end()){
                // 缓存命中 
                aiHelper = it->second;
                SYLAR_LOG_INFO(g_logger) << "Cache hit for AIHelper. userId=" << userid 
                                         << ", sessionId=" << sessionid;
            }else{
                // 缓存未命中，需要从数据库加载并更新缓存 
                lock.unlock(); // 加载数据库 解锁
                aiHelper = m_server->loadHistoryForSession(userid, sessionid);
                lock.lock(); // 更新map

                // 双重检查，防止并发加载
                if (userSessions.find(sessionid) == userSessions.end()) {
                    userSessions[sessionid] = aiHelper;
                } else {
                    aiHelper = userSessions[sessionid];
                }
            }
        }

        // 4. 构建成功响应
        Json::Value successResp;
        successResp["success"] = true;
        Json::Value historyArray(Json::arrayValue);
        auto messages = aiHelper->getMessages();
        // 返回消息
        for (size_t i = 0; i < messages.size(); i++){
            Json::Value msgJson;
            msgJson["is_user"] = (i % 2 == 0);
            msgJson["content"] = messages[i].first;
            msgJson["ts"] = (Json::Int64)messages[i].second;
            historyArray.append(msgJson);
            
        }
        successResp["history"] = historyArray;

        // SYLAR_LOG_INFO(g_logger) << "history messages: " << JsonUtil::ToString(historyArray);

        response->setStatus(HttpStatus::OK);
        response->setBody(JsonUtil::ToString(successResp));
    } catch (const std::exception& e) {
        //  统一异常处理 
        SYLAR_LOG_ERROR(g_logger) << "Exception in ChatHistoryServlet: " << e.what();
        Json::Value failureResp;
        failureResp["status"] = "error";
        failureResp["message"] = e.what();
        
        // 根据异常类型判断状态码
        if (dynamic_cast<const std::invalid_argument*>(&e)) {
            response->setStatus(HttpStatus::BAD_REQUEST); // 400
        } else if (dynamic_cast<const std::runtime_error*>(&e) && std::string(e.what()).find("Unauthorized") != std::string::npos) {
            response->setStatus(HttpStatus::UNAUTHORIZED); // 401
        } else {
            response->setStatus(HttpStatus::INTERNAL_SERVER_ERROR); // 500
        }
        
        response->setBody(JsonUtil::ToString(failureResp));
        response->setClose(true);
    }

    return 0;
}