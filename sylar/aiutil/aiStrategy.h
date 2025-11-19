#pragma once

#include <memory>
#include <string>
#include <vector>
#include <utility>
#include <iostream>
#include <sstream>

#include "sylar/util/json_util.h"

class AIStrategy{
public:
    typedef std::shared_ptr<AIStrategy> ptr;

    virtual ~AIStrategy() = default;

    // 返回特定 AI 服务的端点 URL
    virtual std::string getApiUrl() const = 0;

    // 提供 API 访问的key
    virtual std::string getApiKey() const = 0;

    // 指定 AI 模型标识符
    virtual std::string getModel() const = 0;

    // 构建特定大模型的 JSON 请求负载
    virtual Json::Value buildRequest(const std::vector<std::pair<std::string, long long>>& messages) const = 0;

    // 从特定大模型的格式中提取 AI 响应
    virtual std::string parserResponse(const Json::Value& response) const = 0;

    bool m_isMCPModel = false;
};

class AliyunStrategy : public AIStrategy{
public:
    AliyunStrategy();

    std::string getApiUrl() const override;
    std::string getApiKey() const override;
    std::string getModel() const override;

    Json::Value buildRequest(const std::vector<std::pair<std::string, long long>>& messages) const override;
    std::string parserResponse(const Json::Value& response) const override;

private:
    std::string m_apiKey;
};

class DouBaoStrategy  : public AIStrategy{
public:
    DouBaoStrategy();

    std::string getApiUrl() const override;
    std::string getApiKey() const override;
    std::string getModel() const override;

    Json::Value buildRequest(const std::vector<std::pair<std::string, long long>>& messages) const override;
    std::string parserResponse(const Json::Value& response) const override;

private:
    std::string m_apiKey;
};

class AliyunRAGStrategy : public AIStrategy{
public:
    AliyunRAGStrategy();

    std::string getApiUrl() const override;
    std::string getApiKey() const override;
    std::string getModel() const override;

    Json::Value buildRequest(const std::vector<std::pair<std::string, long long>>& messages) const override;
    std::string parserResponse(const Json::Value& response) const override;

private:
    std::string m_apiKey;
};

class AliyunMcpStrategy : public AIStrategy{
public:
    AliyunMcpStrategy();

    std::string getApiUrl() const override;
    std::string getApiKey() const override;
    std::string getModel() const override;

    Json::Value buildRequest(const std::vector<std::pair<std::string, long long>>& messages) const override;
    std::string parserResponse(const Json::Value& response) const override;

private:
    std::string m_apiKey;
};