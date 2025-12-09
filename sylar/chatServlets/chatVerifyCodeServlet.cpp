#include "chatVerifyCodeServlet.h"
#include "sylar/log.h"
#include "sylar/db/redis.h"
#include "sylar/util/json_util.h"
#include "sylar/aiutil/aiEmail.h"
#include <random>

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

static std::string generateCode() {
    // 线程安全的随机数生成
    static thread_local std::mt19937 generator(std::random_device{}());
    std::uniform_int_distribution<int> distribution(100000, 999999);
    
    return std::to_string(distribution(generator));
}

http::ChatVerifyCodeServlet::ChatVerifyCodeServlet(ChatServer* chatserver)
    : Servlet("ChatVerifyCodeServlet"), m_server(chatserver){
}


int32_t http::ChatVerifyCodeServlet::handle(HttpRequest::ptr request,
                                HttpResponse::ptr response,
                                HttpSession::ptr session) {
    
    response->setHeader("Content-Type", "application/json");
    Json::Value respJson;
    try{
        // 1. 解析请求参数 用户邮箱地址
        auto body = request->getBody();
        Json::Value reqJson;
        if (!JsonUtil::FromString(reqJson, body)) {
            throw std::invalid_argument("Invalid JSON format");
        }

        std::string email = JsonUtil::GetString(reqJson, "email");
        if (email.empty()) {
            throw std::invalid_argument("Email is required");
        }
        
        // 2. 连接redis
        auto redis = RedisMgr::GetInstance()->get("cache");
        if(!redis){
            SYLAR_LOG_ERROR(g_logger) << "Redis connect failed";
            throw std::runtime_error("Internal server error (Redis)");
        }
        std::string redisKey = "verify_code:" + email;

        // 3. 防抖限制检查

        // 4. 存入 Redis
        std::string code = generateCode();

        auto reply = redis->cmd("SETEX %s %d %s", redisKey.c_str(), 180, code.c_str()); // 3分钟
        if(!reply || reply->type == REDIS_REPLY_ERROR){
            SYLAR_LOG_ERROR(g_logger) << "Redis set failed: " << (reply ? reply->str : "null");
            throw std::runtime_error("Save code failed");
        }

        // 5. 发送邮件——同步等待发送结果
        bool sendOk = AIEmail::SendVerifyCode(email, code);
        if(sendOk){
            respJson["success"] = true;
            respJson["msg"] = "验证码已发送，请查收邮件";
        }else{
            respJson["success"] = false;
            respJson["msg"] = "邮件发送失败，请检查邮箱地址或稍后重试";
        }
    } catch (const std::exception& e) {
        SYLAR_LOG_ERROR(g_logger) << "VerifyCode exception: " << e.what();
        respJson["success"] = false;
        respJson["msg"] = e.what();
    }

    response->setBody(JsonUtil::ToString(respJson));
    return 0;
}