#include "aiHelper.h"
#include "sylar/mq/MQManager.h"
#include "sylar/http/http_connection.h"
#include "sylar/log.h"
#include "sylar/db/mysql.h"

#include <chrono>

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

AIHelper::AIHelper()
{
    // 默认使用阿里云大模型
    strategy = StrategyFactoryMgr::GetInstance()->create("1");
}

void AIHelper::setStrategy(AIStrategy::ptr strat)
{
    strategy = strat;
    SYLAR_LOG_INFO(g_logger) << "Strategy switched to: " << strategy->getModel();
}

void AIHelper::addMessage(int userid, const std::string &username, bool is_user, const std::string &userinput, const std::string &sessionid)
{
    auto now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    // SYLAR_LOG_INFO(g_logger) << "[" + username + "] addMessage " + (is_user ? "question: " : "ai answer: ") + userinput;
    // 消息, 时间戳
    messages.push_back({userinput, ms});
    // 消息队列异步入库
    pushMessageToMysql(userid, username, is_user, userinput, ms, sessionid);
}

void AIHelper::restoreMessage(const std::string &userinput, long long ms)
{
    messages.push_back({userinput, ms});
}

// 发送聊天消息，返回AI的响应内容
std::string AIHelper::chat(int userid, const std::string &username, const std::string &sessionid,
                           const std::string &userquestion, const std::string &modeltype)
{
    // 设置策略
    setStrategy(StrategyFactoryMgr::GetInstance()->create(modeltype));

    if (false == strategy->m_isMCPModel)
    {
        // 添加用户问题
        addMessage(userid, username, true, userquestion, sessionid);
        Json::Value payload = strategy->buildRequest(messages);

        // 执行请求
        Json::Value response = executeCurl(payload);
        // 返回内容
        std::string answer = strategy->parserResponse(response);
        // SYLAR_LOG_INFO(g_logger) << "AI chat answer: " << answer;

        // 添加模型回答
        addMessage(userid, username, false, answer, sessionid);
        return answer.empty() ? "[Error] 无法解析响应" : answer;
    }
    // 说明支持MCP
    AIConfig config;
    config.loadFromFile("/config.json");
    // 构建MCP提示词
    std::string tempUserQuestion = config.buildPrompt(userquestion);
    SYLAR_LOG_INFO(g_logger) << "tempUserQuestion is " << tempUserQuestion;
    messages.push_back({tempUserQuestion, 0});

    // 根据 messages 创建请求
    Json::Value firstReq = strategy->buildRequest(messages);
    // 执行请求
    Json::Value firstResq = executeCurl(firstReq);
    // 模型回答--返回需要调用工具及参数
    std::string aiResult = strategy->parserResponse(firstResq);
    // 用完立即移除MCP提示词
    messages.pop_back();

    SYLAR_LOG_INFO(g_logger) << "aiResult is " << aiResult;
    // 解析AI响应（是否工具调用）
    AIToolCall call = config.parseAIResponse(aiResult);

    // 情况1：AI 不调用工具
    if (!call.isToolCall)
    {
        // 直接存入 问题 和 回答
        addMessage(userid, username, true, userquestion, sessionid);
        addMessage(userid, username, false, aiResult, sessionid);

        SYLAR_LOG_INFO(g_logger) << "No tools required";
        return aiResult;
    }

    // 情况2：AI 调用工具
    Json::Value toolResult;
    AIToolRegistry registry;
    try
    {
        // 调用工具函数返回结果
        toolResult = registry.invoke(call.toolName, call.args);
        SYLAR_LOG_INFO(g_logger) << "Tool call success";
    }
    catch (const std::exception &e)
    {
        // 报错
        std::string err = "[工具调用失败] " + std::string(e.what());
        addMessage(userid, username, true, userquestion, sessionid);
        addMessage(userid, username, false, err, sessionid);

        SYLAR_LOG_INFO(g_logger) << "Tool call failed: " << std::string(e.what());
        return err;
    }

    // 第二次调用 用同样的 prompt_template，但说明工具执行过
    std::string secondPrompt = config.buildToolResultPrompt(userquestion, call.toolName, call.args, toolResult);

    SYLAR_LOG_INFO(g_logger) << "secondPrompt is " << secondPrompt;
    messages.push_back({secondPrompt, 0});

    // 根据 messages 创建请求
    Json::Value secondReq = strategy->buildRequest(messages);
    // 执行请求
    Json::Value secondResq = executeCurl(secondReq);
    // 解析响应
    std::string finalAnswer = strategy->parserResponse(secondResq);
    // 删除包含提示词的信息
    messages.pop_back();

    SYLAR_LOG_INFO(g_logger) << "finalAnswer is " << finalAnswer;

    addMessage(userid, username, true, userquestion, sessionid);
    addMessage(userid, username, false, finalAnswer, sessionid);
    return finalAnswer;
}

// 流式输出
std::string AIHelper::chatStream(int userid, const std::string &username, const std::string &sessionid,
                                 const std::string &userquestion, const std::string &modeltype,
                                 std::function<bool(const std::string &)> clientSender)
{
    // 设置策略
    setStrategy(StrategyFactoryMgr::GetInstance()->create(modeltype));

    return "未实现";
}

Json::Value AIHelper::request(const Json::Value &payload)
{
    return executeCurl(payload);
}

std::vector<std::pair<std::string, long long>> AIHelper::getMessages()
{
    // int i = 0;
    // for(auto message : messages){
    //     SYLAR_LOG_INFO(g_logger) << "getMessages[" << (i++ % 2 == 0 ? "user" : "AI") << "]" << message.first;
    // }
    return messages;
}

Json::Value AIHelper::executeCurl(const Json::Value &payload)
{
    // 1. 获取 URL 和 API Key
    std::string url = strategy->getApiUrl();
    std::string api_key = strategy->getApiKey();

    // 2. 准备 Headers
    std::map<std::string, std::string> headers;
    headers["Authorization"] = "Bearer " + api_key;
    // 显式指定
    headers["Content-Type"] = "application/json";

    // 3. 将 Json::Value 转换为字符串
    std::string payloadStr = JsonUtil::ToString(payload);

    // 4. HTTP 客户端发起 POST 请求
    auto http_result = http::HttpConnection::DoPost(
        url,       // 请求url
        60 * 1000, // 超时时间 60s
        headers,   // 请求头
        payloadStr // 请求内容
    );

    // 5. 处理响应结果
    if (!http_result)
    {
        throw std::runtime_error("HTTP request failed: result is null");
    }
    if (http_result->result != 0)
    { // 0 代表 OK
        throw std::runtime_error("HTTP request failed: " + http_result->error);
    }
    // 检查响应对象是否存在
    if (!http_result->response)
    {
        throw std::runtime_error("HTTP request failed: response is null");
    }

    std::string response_body = http_result->response->getBody();

    // 6. 将响应字符串解析回 Json::Value
    Json::Value response_json;
    if (JsonUtil::FromString(response_json, response_body))
    {
        return response_json;
    }
    else
    {
        throw std::runtime_error("Failed to parse JSON response: " + response_body);
    }
}

// 生产者：创建描述sql的Json消息
void AIHelper::pushMessageToMysql(int userid, const std::string &username, bool is_user, const std::string &userinput, long long ms, const std::string &sessionid)
{
    // SQL 语句模板，使用 '?'作为占位符——消费者的sql语句
    // const std::string sql = "INSERT INTO chat_message (id, username, session_id, is_user, content, ts) "
    //                         "VALUES (?, ?, ?, ?, ?, ?)";

    // 1. 创建一个 Json::Value 对象来描述任务
    Json::Value task_payload;

    // 2. 将所有需要的参数放入一个 "data" 对象中
    Json::Value data;
    data["id"] = userid;
    data["username"] = username;
    data["session_id"] = sessionid;
    data["is_user"] = is_user;
    data["content"] = userinput;
    data["ts"] = (Json::Int64)ms; // 显式转换为 Json::Int64 以保证类型正确
    task_payload["data"] = data;

    // 3. 将 Json::Value 对象序列化为字符串
    std::string message_body = JsonUtil::ToString(task_payload);
    SYLAR_LOG_INFO(g_logger) << "[" + username + "] pushMessage :" + message_body;
    // 4. 将序列化后的 JSON 字符串发布到消息队列 -- 消费者来拼接sql
    MQMgr::GetInstance()->publish("sql_queue", message_body);
}
