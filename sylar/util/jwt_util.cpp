#include "jwt_util.h"
#include "sylar/log.h"
#include "sylar/config.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

static ConfigVar<std::string>::ptr SECRET_KEY = 
    Config::Lookup("jwt.secret_key", std::string("aichat"), "JWT Token Key");

const std::string JWTUtil::m_SECRET_KEY = SECRET_KEY->getValue();

std::string JWTUtil::createToken(int userId, const std::string& username){
    auto now = std::chrono::system_clock::now();
    // 过期时间
    auto expire = now + std::chrono::hours(1);

    auto token = jwt::create()
        .set_issuer("aichat")
        .set_type("JWS")
        .set_payload_claim("id", jwt::claim(std::to_string(userId)))
        .set_payload_claim("username", jwt::claim(username))
        .set_issued_at(now)
        .set_expires_at(expire)
        .sign(jwt::algorithm::hs256{m_SECRET_KEY});

    return token;
}

int JWTUtil::verifyToken(const std::string& token){
    try{
        auto decoded = jwt::decode(token);
        auto verifier = jwt::verify()
            .allow_algorithm(jwt::algorithm::hs256{m_SECRET_KEY})
            .with_issuer("aichat");
        
        // 验证签名和过期时间
        verifier.verify(decoded);
        // 获取用户 id
        std::string userid = decoded.get_payload_claim("id").as_string();
        return std::stoi(userid);
    } catch(const std::exception& e){
        SYLAR_LOG_ERROR(g_logger) << "JWT verify err: " << e.what();
        return -1; 
    }
}