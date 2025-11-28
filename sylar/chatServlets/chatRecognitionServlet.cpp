#include "chatRecognitionServlet.h"
#include "sylar/aiutil/aiSpeechProcessor.h"
#include "sylar/util/json_util.h"
#include "sylar/log.h"
#include "sylar/config.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

// 将 API Keys 移至配置文件 strategy.h也要修改
static ConfigVar<std::string>::ptr g_baidu_clientid = 
    Config::Lookup("baidu.ai.client_id", std::string("Yq4p9b5emezQn0xj9PORxQul"), "Baidu AI Client ID");

static ConfigVar<std::string>::ptr g_baidu_clientsecret =
    Config::Lookup("baidu.ai.client_secret", std::string("7nKdjzONYBTqFg2QYB5vlGMN1pRsTtGe"), "Baidu AI Client Secret");

http::ChatRecognitionServlet::ChatRecognitionServlet(ChatServer* server)
    : Servlet("ChatRecognitionServlet"), m_server(server) {}

int32_t http::ChatRecognitionServlet::handle(HttpRequest::ptr request,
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

        // 2. 获取语音
        std::string body = request->getBody();
        Json::Value jsonBody;
        if (!JsonUtil::FromString(jsonBody, body)) {
            throw std::invalid_argument("Invalid JSON body");
        }

        std::string audioData = JsonUtil::GetString(jsonBody, "audio"); // Base64 字符串
        if (audioData.empty()) {
            throw std::invalid_argument("Audio data is empty");
        }

        // 3. 获取 API Keys（配置文件中获取）
        std::string clientid = g_baidu_clientid->getValue();
        std::string clientSecret = g_baidu_clientsecret->getValue();
        if (clientid.empty() || clientSecret.empty()) {
            throw std::runtime_error("Baidu AI API Keys are not configured.");
        }

        // 4. 调用语音识别服务
        AISpeechProcessor speechProcessor(clientid, clientSecret);
        if(!speechProcessor.init()){
            throw std::runtime_error("Failed to initialize speech processor (get access token).");
        }
        // 百度通常要求：format="pcm", rate=16000, channel=1
        std::string text = speechProcessor.recognize(audioData);
        if (text.empty()) {
            throw std::runtime_error("Recognition failed (empty result)");
        }

        // 5. 返回结果
        Json::Value resp;
        resp["success"] = true;
        resp["text"] = text;
        
        response->setStatus(HttpStatus::OK);
        response->setBody(JsonUtil::ToString(resp));
    } catch (const std::exception& e) {
        SYLAR_LOG_ERROR(g_logger) << "Recognition Error: " << e.what();
        Json::Value err;
        err["success"] = false;
        err["message"] = e.what();
        response->setStatus(HttpStatus::INTERNAL_SERVER_ERROR);
        response->setBody(JsonUtil::ToString(err));
    }      
    return 0;
}