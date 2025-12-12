#include "chatSpeechServlet.h"
#include "sylar/util/json_util.h"
#include "sylar/log.h"
#include "sylar/config.h"
#include "sylar/aiutil/aiSpeechProcessor.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");
// 将 API Keys 移至配置文件 strategy.h也要修改
static ConfigVar<std::string>::ptr g_baidu_clientid = 
    Config::Lookup("baidu.ai.client_id", std::string("Yq4p9b5emezQn0xj9PORxQul"), "Baidu AI Client ID");

static ConfigVar<std::string>::ptr g_baidu_clientsecret =
    Config::Lookup("baidu.ai.client_secret", std::string("7nKdjzONYBTqFg2QYB5vlGMN1pRsTtGe"), "Baidu AI Client Secret");

http::ChatSpeechServlet::ChatSpeechServlet(ChatServer* server)
    : Servlet("ChatSpeechServlet"), m_server(server){
}

int32_t http::ChatSpeechServlet::handle(HttpRequest::ptr request,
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

        // 2. 解析请求体，获取要转换的文本
        std::string text_to_synthesize;
        std::string body = request->getBody();
        if(!body.empty()){
            Json::Value body_json;
            if (JsonUtil::FromString(body_json, body)) {
                text_to_synthesize = JsonUtil::GetString(body_json, "text");
            }
        }
        if(text_to_synthesize.empty()){
            throw std::invalid_argument("'text' field is required in the request body.");
        }

        // 3. 获取 API Keys（配置文件中获取）
        std::string clientid = g_baidu_clientid->getValue();
        std::string clientSecret = g_baidu_clientsecret->getValue();
        if (clientid.empty() || clientSecret.empty()) {
            throw std::runtime_error("Baidu AI API Keys are not configured.");
        }

        // 4. 调用语音合成服务
        AISpeechProcessor speechProcessor(clientid, clientSecret);
        if(!speechProcessor.init()){
            throw std::runtime_error("Failed to initialize speech processor (get access token).");
        }
        std::string speechUrl;
        if(text_to_synthesize.size() <= 100){
            speechUrl = speechProcessor.synthesize_short(text_to_synthesize);
        }else{
            speechUrl = speechProcessor.synthesize(text_to_synthesize);
        }
        if(speechUrl.empty()){
            throw std::runtime_error("Failed to synthesize speech. The result URL is empty.");
        }

        // 5. 构建成功响应
        Json::Value successResp;
        successResp["success"] = true;
        successResp["url"] = speechUrl;
        response->setStatus(HttpStatus::OK);
        response->setBody(JsonUtil::ToString(successResp));
    } catch (const std::exception& e) {
        // 统一异常处理
        SYLAR_LOG_ERROR(g_logger) << "Exception in ChatSpeechServlet: " << e.what();
        Json::Value failureResp;
        failureResp["status"] = "error";
        failureResp["message"] = e.what();
        
        if (std::string(e.what()).find("Unauthorized") != std::string::npos) {
            response->setStatus(HttpStatus::UNAUTHORIZED);
        } else if (dynamic_cast<const std::invalid_argument*>(&e)) {
            response->setStatus(HttpStatus::BAD_REQUEST);
        } else {
            response->setStatus(HttpStatus::INTERNAL_SERVER_ERROR);
        }
        
        response->setBody(JsonUtil::ToString(failureResp));
        response->setClose(true);
    }
    return 0;

}