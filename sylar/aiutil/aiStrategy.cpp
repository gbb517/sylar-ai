#include "aiStrategy.h"
#include "aiFactory.h"

#include "sylar/log.h"
#include "sylar/config.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");
// 配置文件 加载
static ConfigVar<std::string>::ptr g_aliyun_apikey =
    Config::Lookup("api_keys.aliyun", std::string("sk-0459b6701a44426c819847d09750c0f9"), "DASHSCOPE API Key");
static ConfigVar<std::string>::ptr g_doubao_apikey =
    Config::Lookup("api_keys.doubao", std::string("b1ad95fd-5e70-4db9-9fb3-28323b69e971"), "DOUBAO API Key");
static ConfigVar<std::string>::ptr g_aliyunRAG_id =
    Config::Lookup("api_keys.aliyun_rag", std::string("25110a585a924de497dcbc8376570af5"), "Knowledge Base ID");

AliyunStrategy::AliyunStrategy()
{
    const std::string key = g_aliyun_apikey->getValue();
    if (key.empty())
    {
        SYLAR_LOG_ERROR(g_logger) << "Aliyun API Key not found!";
        return;
    }
    m_apiKey = key;
    m_isMCPModel = false;
}

std::string AliyunStrategy::getApiUrl() const
{
    return "https://dashscope.aliyuncs.com/compatible-mode/v1/chat/completions";
}

std::string AliyunStrategy::getApiKey() const
{
    return m_apiKey;
}

std::string AliyunStrategy::getModel() const
{
    return "qwen-plus";
}

Json::Value AliyunStrategy::buildRequest(const std::vector<std::pair<std::string, long long>> &messages) const
{
    Json::Value payload;
    payload["model"] = getModel();
    // 创建message对话数组
    Json::Value msgArray(Json::arrayValue);
    // 填充历史对话
    for (size_t i = 0; i < messages.size(); i++)
    {
        Json::Value msg; // 单次对话
        msg["role"] = (i % 2 == 0 ? "user" : "assistant");
        msg["content"] = messages[i].first;
        msgArray.append(msg);
    }
    payload["messages"] = msgArray;

    return payload;
}

std::string AliyunStrategy::parserResponse(const Json::Value &response) const
{
    // 检查返回 choices.message.content
    if (!response.isMember("choices") || response["choices"].empty())
    {
        if (response.isMember("error"))
        {
            return std::string("[LLM error] ") + JsonUtil::GetString(response["error"], "message");
        }
        return {};
    }
    const Json::Value &message = response["choices"][0]["message"];
    return JsonUtil::GetString(message, "content");
}

DouBaoStrategy::DouBaoStrategy()
{
    const std::string key = g_doubao_apikey->getValue();
    if (key.empty())
    {
        SYLAR_LOG_ERROR(g_logger) << "DOUBAO API Key not found!";
        return;
    }
    m_apiKey = key;
    m_isMCPModel = false;
}

std::string DouBaoStrategy::getApiUrl() const
{
    return "https://ark.cn-beijing.volces.com/api/v3/chat/completions";
}

std::string DouBaoStrategy::getApiKey() const
{
    return m_apiKey;
}

std::string DouBaoStrategy::getModel() const
{
    return "doubao-seed-1-6-thinking-250715";
}

Json::Value DouBaoStrategy::buildRequest(const std::vector<std::pair<std::string, long long>> &messages) const
{
    SYLAR_LOG_INFO(g_logger) << "Building request for DouBaoStrategy, model=" << getModel();
    Json::Value payload;
    payload["model"] = getModel();
    // 创建message对话数组
    Json::Value msgArray(Json::arrayValue);
    // 填充历史对话
    for (size_t i = 0; i < messages.size(); i++)
    {
        Json::Value msg; // 单次对话
        msg["role"] = (i % 2 == 0 ? "user" : "assistant");
        msg["content"] = messages[i].first;
        msgArray.append(msg);
    }
    payload["messages"] = msgArray;

    return payload;
}

std::string DouBaoStrategy::parserResponse(const Json::Value &response) const
{
    // 检查返回 choices.message.content
    if (!response.isMember("choices") || response["choices"].empty())
    {
        return {};
    }
    const Json::Value &message = response["choices"][0]["message"];
    return JsonUtil::GetString(message, "content");
}

AliyunRAGStrategy::AliyunRAGStrategy()
{
    const std::string key = g_aliyun_apikey->getValue();
    if (key.empty())
    {
        SYLAR_LOG_ERROR(g_logger) << "Aliyun API Key not found!";
        return;
    }
    m_apiKey = key;
    m_isMCPModel = false;
}

std::string AliyunRAGStrategy::getApiUrl() const
{
    // 25110a585a924de497dcbc8376570af5
    const std::string id = g_aliyunRAG_id->getValue();
    if (id.empty())
    {
        SYLAR_LOG_ERROR(g_logger) << "Knowledge_Base_ID not found!";
        throw std::runtime_error("AliyunRAG Error");
    }
    return "https://dashscope.aliyuncs.com/api/v1/apps/" + id + "/completion";
}

std::string AliyunRAGStrategy::getApiKey() const
{
    return m_apiKey;
}

std::string AliyunRAGStrategy::getModel() const
{
    return "";
}

Json::Value AliyunRAGStrategy::buildRequest(const std::vector<std::pair<std::string, long long>> &messages) const
{
    Json::Value payload;
    // 创建message对话数组
    Json::Value msgArray(Json::arrayValue);
    // 填充历史对话
    for (size_t i = 0; i < messages.size(); i++)
    {
        Json::Value msg; // 单次对话
        msg["role"] = (i % 2 == 0 ? "user" : "assistant");
        msg["content"] = messages[i].first;
        msgArray.append(msg);
    }
    payload["input"]["messages"] = msgArray;
    payload["parameters"] = Json::objectValue;
    return payload;
}

std::string AliyunRAGStrategy::parserResponse(const Json::Value &response) const
{
    // 检查返回 output.text
    if (!response.isMember("output") || response["output"].empty())
    {
        return {};
    }
    const Json::Value &output = response["output"];
    return JsonUtil::GetString(output, "text");
}

AliyunMcpStrategy::AliyunMcpStrategy()
{
    const std::string key = g_aliyun_apikey->getValue();
    if (key.empty())
    {
        SYLAR_LOG_ERROR(g_logger) << "Aliyun API Key not found!";
        return;
    }
    m_apiKey = key;
    m_isMCPModel = true;
}

std::string AliyunMcpStrategy::getApiUrl() const
{
    return "https://dashscope.aliyuncs.com/compatible-mode/v1/chat/completions";
}

std::string AliyunMcpStrategy::getApiKey() const
{
    return m_apiKey;
}

std::string AliyunMcpStrategy::getModel() const
{
    return "qwen-plus";
}

Json::Value AliyunMcpStrategy::buildRequest(const std::vector<std::pair<std::string, long long>> &messages) const
{
    Json::Value payload;
    payload["model"] = getModel();
    // 创建message对话数组
    Json::Value msgArray(Json::arrayValue);
    // 填充历史对话
    for (size_t i = 0; i < messages.size(); i++)
    {
        Json::Value msg; // 单次对话
        msg["role"] = (i % 2 == 0 ? "user" : "assistant");
        msg["content"] = messages[i].first;
        msgArray.append(msg);
    }
    payload["messages"] = msgArray;

    return payload;
}

std::string AliyunMcpStrategy::parserResponse(const Json::Value &response) const
{
    // 检查返回 choices.message.content
    if (!response.isMember("choices") || response["choices"].empty())
    {
        if (response.isMember("error"))
        {
            return std::string("[LLM error] ") + JsonUtil::GetString(response["error"], "message");
        }
        return {};
    }
    const Json::Value &message = response["choices"][0]["message"];
    return JsonUtil::GetString(message, "content");
}

static StrategyRegister<AliyunStrategy> regAliyun("1");
static StrategyRegister<DouBaoStrategy> regDoubao("2");
static StrategyRegister<AliyunRAGStrategy> regAliyunRag("3");
static StrategyRegister<AliyunMcpStrategy> regAliyunMcp("4");