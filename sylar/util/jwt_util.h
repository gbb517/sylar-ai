#pragma once

#include <jwt-cpp/jwt.h>
#include <string>
#include <chrono>

class JWTUtil{
public:
    // 定义密钥
    static const std::string m_SECRET_KEY;

    // 生成 Token
    static std::string createToken(int userId, const std::string& username);

    // 解析并验证 Token，验证失败返回 -1
    static int verifyToken(const std::string& token);
};