#include "aiHelper.h"
#include "sylar/mq/MQManager.h"
#include "sylar/http/http_connection.h"
#include "sylar/log.h"
#include "sylar/db/mysql.h"
#include "sylar/config.h"
#include "mcp/mcp_stdio_client.h"

#include <chrono>

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");
// Optional MQ forwarding; disabled by default to avoid broker dependency during tests
static ConfigVar<bool>::ptr g_mq_enable = Config::Lookup("mq.enable", false, "enable mq publish");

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
    // 说明支持MCP：走“模型决定工具 + MCP 执行 + 再补全”流程
    AIConfig config;
    if (!config.loadFromFile("/config.json"))
    {
        std::string err = "[配置加载失败] /config.json";
        addMessage(userid, username, true, userquestion, sessionid);
        addMessage(userid, username, false, err, sessionid);
        return err;
    }

    // 1) 给模型的首次提问，包含工具列表的提示词
    std::string tempUserQuestion = config.buildPrompt(userquestion);
    SYLAR_LOG_INFO(g_logger) << "tempUserQuestion is " << tempUserQuestion;
    messages.push_back({tempUserQuestion, 0});

    Json::Value firstReq = strategy->buildRequest(messages);
    Json::Value firstResq = executeCurl(firstReq);
    std::string aiResult = strategy->parserResponse(firstResq);
    messages.pop_back();

    SYLAR_LOG_INFO(g_logger) << "aiResult is " << aiResult;
    AIToolCall call = config.parseAIResponse(aiResult);

    // 无工具调用，直接返回
    if (!call.isToolCall)
    {
        addMessage(userid, username, true, userquestion, sessionid);
        addMessage(userid, username, false, aiResult, sessionid);
        SYLAR_LOG_INFO(g_logger) << "No tools required";
        return aiResult;
    }

    // 2) 通过 MCP stdio 子进程调用工具
    static ConfigVar<std::string>::ptr g_mcp_cmd =
        Config::Lookup("mcp.server_cmd", std::string("bin/mcp_tool_server"), "MCP stdio server command");

    MCPStdioClient mcp;
    if (!mcp.start(g_mcp_cmd->getValue()))
    {
        std::string err = "[工具调用失败] mcp server start failed";
        addMessage(userid, username, true, userquestion, sessionid);
        addMessage(userid, username, false, err, sessionid);
        SYLAR_LOG_ERROR(g_logger) << err;
        return err;
    }

    // 可选：预热 tools/list，失败不终止，仅记录
    try
    {
        mcp.listTools();
    }
    catch (const std::exception &e)
    {
        SYLAR_LOG_WARN(g_logger) << "listTools warning: " << e.what();
    }

    Json::Value toolResult;
    try
    {
        // Allow more time for tools (e.g., external HTTP) to respond
        toolResult = mcp.callTool(call.toolName, call.args, 20000);
        SYLAR_LOG_INFO(g_logger) << "Tool call success via MCP";
    }
    catch (const std::exception &e)
    {
        std::string err = "[工具调用失败] " + std::string(e.what());
        addMessage(userid, username, true, userquestion, sessionid);
        addMessage(userid, username, false, err, sessionid);
        SYLAR_LOG_INFO(g_logger) << "Tool call failed: " << e.what();
        return err;
    }

    // 提取文本结果，供日志或兜底
    std::string toolText;
    if (toolResult.isMember("content") && toolResult["content"].isArray() && !toolResult["content"].empty())
    {
        toolText = JsonUtil::GetString(toolResult["content"][0], "text", JsonUtil::ToString(toolResult));
    }
    else
    {
        toolText = JsonUtil::ToString(toolResult);
    }

    // 3) 构造第二轮补全提示，把工具结果告知模型
    std::string secondPrompt = config.buildToolResultPrompt(userquestion, call.toolName, call.args, toolResult);
    SYLAR_LOG_INFO(g_logger) << "secondPrompt is " << secondPrompt;
    messages.push_back({secondPrompt, 0});

    Json::Value secondReq = strategy->buildRequest(messages);
    Json::Value secondResq = executeCurl(secondReq);
    std::string finalAnswer = strategy->parserResponse(secondResq);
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

    if (api_key.empty())
    {
        throw std::runtime_error("API key missing; please set api_keys.aliyun in config");
    }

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
    if (!g_mq_enable->getValue())
    {
        SYLAR_LOG_DEBUG(g_logger) << "MQ disabled, skip publish";
        return;
    }
    try
    {
        MQMgr::GetInstance()->publish("sql_queue", message_body);
    }
    catch (const std::exception &e)
    {
        SYLAR_LOG_WARN(g_logger) << "MQ publish failed: " << e.what();
    }
}
