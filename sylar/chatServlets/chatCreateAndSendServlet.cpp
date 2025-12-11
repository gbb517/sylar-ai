#include "chatCreateAndSendServlet.h"
#include "sylar/util/json_util.h"
#include "sylar/log.h"
#include "sylar/util.h"
#include "sylar/aiutil/aiHelper.h"
#include "sylar/aiutil/aiSessionIdGenerator.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

http::ChatCreateAndSendServlet::ChatCreateAndSendServlet(ChatServer* server)
    : Servlet("ChatCreateAndSendServlet"), m_server(server){}

int32_t http::ChatCreateAndSendServlet::handle(HttpRequest::ptr request,
                                        HttpResponse::ptr response,
                                        HttpSession::ptr session){                                      


    response->setHeader("Content-Type", "application/json");
    try{
        // 1. 用户状态认证 (通过 Cookie)
        std::string authorid = request->getCookie("authorid");
        if (authorid.empty()) {
            throw std::runtime_error("Unauthorized: Missing authorId cookie.");
        }
        ChatServer::UserAuthorInfo userinfo = m_server->getAuthorStore(authorid);
        if (!userinfo.isLoggedIn) {
            throw std::runtime_error("Unauthorized: Invalid session.");
        }
        int userid = userinfo.user_id;
        std::string username = m_server->getUsername(userinfo.user_id);

        // 2. 解析请求体
        std::string userquestion;
        std::string modelType = "1"; // 默认

        std::string body = request->getBody();
        if (!body.empty()) {
            Json::Value body_json;
            if (JsonUtil::FromString(body_json, body)) {
                userquestion = JsonUtil::GetString(body_json, "question");
                modelType = JsonUtil::GetString(body_json, "modelType", "1");
            }
        }
        if (userquestion.empty()) {
            throw std::invalid_argument("'question' is required.");
        }

        // 3. 创建全新的对话会话
        // 3a. 生成该模型下唯一对话 sessionId
        AISessionIdGenerator generator;
        std::string newSessionid = generator.generate();
        SYLAR_LOG_INFO(g_logger) << "Creating new chat session: userId=" << userid
                                 << ", new sessionId=" << newSessionid << ", question= " << userquestion;

        // 3b. 创建一个新的 AIHelper 实例并存入缓存
        auto aiHelper = std::make_shared<AIHelper>();
        // 第一次聊天时更新
        aiHelper->setModelType(modelType);
        {
            MutexType::Lock lock(m_server->m_mutexForChatInfomation);
            // 直接插入，无需检查是否存在，因为ID是新生成的
            m_server->m_chatInfomation[userid][newSessionid] = aiHelper;
            // // 存入 用户 映射对话表
            // m_server->m_sessionsIdsMap[userid].push_back(newSessionid);
        }

        // 4. 调用 AI 核心逻辑发送第一条消息
        std::string aiInformation = aiHelper->chat(userid, username, newSessionid, userquestion, modelType);

        // // 测试 流式输出
        // // 定义发送回调
        // auto clientSender = [session](const std::string& data) -> bool {
        //     // 使用新加的 sendChunk 发送数据块
        //     // 如果 write 返回 <=0，说明客户端断开，返回 false 停止生成
        //     return session->sendChunk(data) > 0;
        // };
        // std::string aiInformation = aiHelper->chatStream(userid, username, newSessionid, userquestion, modelType, clientSender);

        // session->sendChunkEnd();
        // response->setStatus(HttpStatus::OK);
        // response->setBody(""); 

        // 5. 构建成功响应
        Json::Value successResp;
        successResp["success"] = true;
        successResp["information"] = aiInformation;
        successResp["sessionId"] = newSessionid;  // 表示对话id

        response->setStatus(HttpStatus::OK);
        response->setBody(JsonUtil::ToString(successResp));

        SYLAR_LOG_INFO(g_logger) << "Sending response: " << JsonUtil::ToString(successResp); 
    }                                        
    catch (const std::exception& e) {
        // 统一异常处理 
        SYLAR_LOG_ERROR(g_logger) << "Exception in ChatCreateAndSendServlet: " << e.what();
        Json::Value failureResp;
        failureResp["status"] = "error";
        failureResp["message"] = e.what();
        
        // 根据异常类型设置状态码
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

