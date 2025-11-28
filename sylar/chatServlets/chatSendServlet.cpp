#include "chatSendServlet.h"
#include "sylar/db/mysql.h"
#include "sylar/log.h"
#include "sylar/aiutil/aiHelper.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

http::ChatSendServlet::ChatSendServlet(ChatServer* server)
    : http::Servlet("ChatSendServlet"), m_server(server){
    // 登录后加载用户历史对话信息
}

// 选择模型对话操作
int32_t http::ChatSendServlet::handle(http::HttpRequest::ptr request,
    http::HttpResponse::ptr response,
    http::HttpSession::ptr session) {
    
    try{
        // 1. 检查用户登录状态,登录信息authorId存储在cookies中
        std::string authorId = request->getCookie("authorid");
        if(authorId == ""){
            // 没有
            // 发送401
            Json::Value errorResp;
            errorResp["status"] = "error";
            errorResp["message"] = "Unauthorized";
            std::string errorBody = JsonUtil::ToString(errorResp);

            response->setStatus(http::HttpStatus::UNAUTHORIZED);
            response->setHeader("Content-Type", "application/json");
            response->setHeader("Content-Length", std::to_string(errorBody.length()));
            response->setBody(errorBody);
            response->setClose(false);
            return 0;
        }
        // 2. 在服务器的会话存储中查找该 authorID
        int userid = 0;
        std::string username;
        bool isloggedin  = false;
        auto session_userinfo = m_server->getAuthorStore(authorId);
        if(session_userinfo.user_id != -1){
            userid = session_userinfo.user_id;
            username = session_userinfo.username;
            isloggedin = session_userinfo.isLoggedIn;
        }
        // 3. 检查登录状态
        if(!isloggedin){
            // 未登录/已下线
            // 发送401
            Json::Value errorResp;
            errorResp["status"] = "error";
            errorResp["message"] = "Unauthorized";
            std::string errorBody = JsonUtil::ToString(errorResp);

            response->setStatus(http::HttpStatus::UNAUTHORIZED);
            response->setHeader("Content-Type", "application/json");
            response->setHeader("Content-Length", std::to_string(errorBody.length()));
            response->setBody(errorBody);
            response->setClose(false);
            return 0;
        }

        // 4. 解析请求体 body
        std::string userQuestion;
        std::string modelType = "1"; // 默认
        std::string sessionId;
        auto body = request->getBody();
        Json::Value body_json;
        if(!body.empty()){
            if (!JsonUtil::FromString(body_json, body)) {
                throw std::runtime_error("Failed to parse request body as JSON");
            }
            userQuestion = JsonUtil::GetString(body_json, "question");
            modelType = JsonUtil::GetString(body_json, "modelType", "1");
            // 对话记录id
            sessionId = JsonUtil::GetString(body_json, "sessionId");
        }
        SYLAR_LOG_INFO(g_logger) << "[ " << sessionId << "] send message: " << userQuestion ;

        // 5. 获取或创建与用户会话绑定的 AIHelper 实例
        AIHelper::ptr aiHelperPtr;
        {
            MutexType::Lock lock(m_server->m_mutexForChatInfomation);
            auto& userSessions = m_server->m_chatInfomation[userid];
            if(userSessions.find(sessionId) == userSessions.end()){
                // 如果是新会话，创建新的 AIHelper
                userSessions.emplace(
                    sessionId,
                    std::make_shared<AIHelper>()
                );
            }
            // 获取，之后调用
            aiHelperPtr = userSessions[sessionId];
        }

        // 6. 调用 AI 核心逻辑
        std::string aiInformation = aiHelperPtr->chat(userid, username, sessionId, userQuestion, modelType);

        // // 测试 流式输出
        // // 定义发送回调
        // auto clientSender = [session](const std::string& data) -> bool {
        //     // 使用新加的 sendChunk 发送数据块
        //     // 如果 write 返回 <=0，说明客户端断开，返回 false 停止生成
        //     return session->sendChunk(data) > 0;
        // };
        // std::string aiInformation = aiHelperPtr->chatStream(userid, username, sessionId, userQuestion, modelType, clientSender);

        // session->sendChunkEnd();
        // response->setStatus(HttpStatus::OK);
        // response->setBody(""); 

        // 7. 构建成功响应
        Json::Value successResp;
        successResp["success"] = true;
        successResp["information"] = aiInformation; 

        response->setStatus(http::HttpStatus::OK); // 200
        response->setHeader("Content-Type", "application/json");
        response->setBody(JsonUtil::ToString(successResp));


        return 0;
    }catch(const std::exception& e){
        // 8. 异常处理
        SYLAR_LOG_ERROR(g_logger) << "Exception in ChatSendServlet: " << e.what();

        Json::Value failureResp;
        failureResp["status"] = "error";
        failureResp["message"] = e.what();
        
        response->setStatus(http::HttpStatus::BAD_REQUEST); // 400
        response->setHeader("Content-Type", "application/json");
        response->setBody(JsonUtil::ToString(failureResp));
        response->setClose(true); // 发生错误时，通常建议关闭连接
        return 0;
    }
}