#pragma once

#include <string>

class AIEmail {
public:
    /**
     * @brief 发送注册验证码
     * @param to_email 收件人邮箱
     * @param code 6位验证码
     * @return true 发送成功, false 失败
     */
    static bool SendVerifyCode(const std::string& to_email, const std::string& code);
};
