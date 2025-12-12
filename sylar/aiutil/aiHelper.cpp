#include "aiHelper.h"
#include "sylar/mq/MQManager.h"
#include "sylar/http/http_connection.h"
#include "sylar/log.h"
#include "sylar/db/mysql.h"

#include <chrono>

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

AIHelper::AIHelper(){
    //默认使用阿里云大模型
    strategy = StrategyFactoryMgr::GetInstance()->create("1");
}

void AIHelper::setStrategy(AIStrategy::ptr strat){
    strategy = strat;
    SYLAR_LOG_INFO(g_logger) << "Strategy switched to: " << strategy->getModel();
}

void AIHelper::addMessage(int userid, const std::string& username, bool is_user, const std::string& userinput, const std::string& sessionid){
    auto now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
    // SYLAR_LOG_INFO(g_logger) << "[" + username + "] addMessage " + (is_user ? "question: " : "ai answer: ") + userinput;
    // 消息, 时间戳
    messages.push_back({userinput, ms});
    // 消息队列异步入库
    pushMessageToMysql(userid, username, is_user, userinput, ms, sessionid, getModelType());
}

void AIHelper::restoreMessage(const std::string& userinput, long long ms){
    messages.push_back({userinput, ms});
}

// 发送聊天消息，返回AI的响应内容
std::string AIHelper::chat(int userid, const std::string& username, const std::string& sessionid, 
                        const std::string& userquestion, const std::string& modeltype){
    // 设置策略
    setStrategy(StrategyFactoryMgr::GetInstance()->create(modeltype));
    
    if(false == strategy->m_isMCPModel){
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
    SYLAR_LOG_INFO(g_logger) <<  "tempUserQuestion is " << tempUserQuestion;
    messages.push_back({tempUserQuestion, 0});

    // 根据 messages 创建请求
    Json::Value firstReq = strategy->buildRequest(messages);
    SYLAR_LOG_INFO(g_logger) << "MCP Request Payload: " << JsonUtil::ToString(firstReq);
    // 执行请求
    Json::Value firstResq = executeCurl(firstReq);
    SYLAR_LOG_INFO(g_logger) << "MCP Raw Response: " << JsonUtil::ToString(firstResq);
    // 模型回答--返回需要调用工具及参数
    std::string aiResult = strategy->parserResponse(firstResq);
    // 用完立即移除MCP提示词
    messages.pop_back();

    SYLAR_LOG_INFO(g_logger) <<  "aiResult is " << aiResult;

    // 如果模型返回空，直接返回错误提示
    if (aiResult.empty()) {
        std::string errMsg = "抱歉，模型未返回有效内容。";
        addMessage(userid, username, true, userquestion, sessionid);
        addMessage(userid, username, false, errMsg, sessionid);
        return errMsg;
    }

    // 解析AI响应（是否工具调用）
    AIToolCall call = config.parseAIResponse(aiResult);

    // 情况1：AI 不调用工具
    if(!call.isToolCall){
        // 直接存入 问题 和 回答
        addMessage(userid, username, true, userquestion, sessionid);
        addMessage(userid, username, false, aiResult, sessionid);

        SYLAR_LOG_INFO(g_logger) << "No tools required" ;
        return aiResult;
    }

    // 情况2：AI 调用工具
    Json::Value toolResult;
    AIToolRegistry registry;
    try{
        // 调用工具函数返回结果
        toolResult = registry.invoke(call.toolName, call.args);
        SYLAR_LOG_INFO(g_logger) << "Tool call success";
    }
    catch(const std::exception& e){
        // 报错
        std::string err = "[工具调用失败] " + std::string(e.what());
        addMessage(userid, username, true, userquestion, sessionid);
        addMessage(userid, username, false, err, sessionid);

        SYLAR_LOG_INFO(g_logger) <<"Tool call failed: " << std::string(e.what());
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
std::string AIHelper::chatStream(int userid, const std::string& username, const std::string& sessionid, 
                    const std::string& userquestion, const std::string& modeltype, 
                    std::function<bool(const std::string&)> clientSender){
   // 1. 初始化策略
   setStrategy(StrategyFactoryMgr::GetInstance()->create(modeltype));
    
   // 2. 处理 MCP Prompt
   //    如果支持 MCP，需要加载配置并包装用户问题
   std::string finalUserQuestion = userquestion;
   bool enableMCP = strategy->m_isMCPModel; // 假设 Strategy 有这个 getter
   
   AIConfig config;
   if (enableMCP) {
       // 这里的路径建议从配置中读取，这里为了演示写死或用相对路径
       if (config.loadFromFile("../resource/config.json")) { // 确保路径正确
           finalUserQuestion = config.buildPrompt(userquestion);
           SYLAR_LOG_INFO(g_logger) << "MCP Prompt built.";
       } else {
           SYLAR_LOG_ERROR(g_logger) << "Failed to load MCP config, fallback to normal mode.";
           enableMCP = false;
       }
   }

   // 3. 存入用户消息 (存入的是经过 Prompt 包装后的，还是原始的，看业务需求，通常存原始的更清晰)
   //    为了让 AI 记住 Prompt，这里 messages 存入包装后的
   //    但数据库记录建议存 userquestion。这里复用 addMessage 可能会存包装后的。
   //    为了简单，我们先存包装后的。
   addMessage(userid, username, true, finalUserQuestion, sessionid);

   // 4. 准备第一轮请求 Payload
   Json::Value payload = strategy->buildRequest(messages);
   payload["stream"] = true; // 开启流式
   // payload["stream_options"]["include_usage"] = true; // 阿里云/OpenAI 支持

   // 用于 SSE 解析的缓冲区 (处理 TCP 拆包)
   std::string buffer_cache;
   // 用于累积完整的回复文本 (用于存库和 MCP 判断)
   std::string full_answer_text;
   
   // 定义通用的流式处理 Lambda
   // 返回 true 继续，false 停止
   auto processStreamChunk = [&](const std::string& raw_chunk) -> bool {
       buffer_cache += raw_chunk;
       
       size_t pos = 0;
       // 循环处理缓冲区中的每一行 "data: ...\n\n"
       while ((pos = buffer_cache.find("\n\n")) != std::string::npos) {
           std::string line = buffer_cache.substr(0, pos);
           buffer_cache.erase(0, pos + 2); // 移除已处理的行和分隔符

           // 忽略空行或 keep-alive 注释
           if (line.empty() || line[0] == ':') continue;

           // 检查 data: 前缀
           const std::string prefix = "data:";
           if (line.compare(0, prefix.size(), prefix) == 0) {
               std::string jsonStr = line.substr(prefix.size()); 
               // 去除前后空格
               size_t first = jsonStr.find_first_not_of(" \t");
               if (std::string::npos == first) continue;
               jsonStr = jsonStr.substr(first);

               // 检查结束标记
               if (jsonStr == "[DONE]") return true;

               // 解析 JSON
               Json::Value node;
               if (JsonUtil::FromString(node, jsonStr)) {
                   // 提取 delta content
                   // 不同模型的字段可能不同，这里以阿里云/OpenAI 为例: choices[0].delta.content
                   std::string content;
                   if (node.isMember("choices") && !node["choices"].empty()) {
                       auto delta = node["choices"][0]["delta"];
                       if (delta.isMember("content")) {
                           content = delta["content"].asString();
                       }
                   }
                   // 兼容某些非标准返回，直接在根节点
                   if (content.empty() && node.isMember("text")) {
                        content = node["text"].asString();
                   }

                   if (!content.empty()) {
                       // A. 累积完整文本
                       full_answer_text += content;

                       // B. 只有在非 MCP 决策阶段，或者虽然是 MCP 但我们想让用户看到思考过程时，才推送
                       // 这里简化逻辑：总是实时推送。
                       // 如果是工具调用 JSON，用户会看到 JSON 代码，这是可以接受的
                       
                       Json::Value chunkResp;
                       chunkResp["content"] = content;
                       // 构造 SSE 消息发送给前端
                       std::string sseMsg = "data: " + JsonUtil::ToString(chunkResp) + "\n\n";
                       
                       if (!clientSender(sseMsg)) {
                           return false; // 客户端断开，停止生成
                       }
                   }
               }
           }
       }
       return true;
   };

   // 5. 执行第一轮请求
   try {
       executeCurlStream(payload, processStreamChunk);
   } catch (const std::exception& e) {
       // 发送错误给前端
       Json::Value err; 
       err["error"] = e.what();
       clientSender("data: " + JsonUtil::ToString(err) + "\n\n");
   }

   // ==================== MCP 逻辑 (第二轮) ====================
   if (enableMCP) {
       // 1. 解析第一轮的完整回复，看是否是工具调用
       AIToolCall call = config.parseAIResponse(full_answer_text);

       if (call.isToolCall) {
           SYLAR_LOG_INFO(g_logger) << "MCP Tool Call detected: " << call.toolName;

           // 3. 执行工具
           Json::Value toolResult;
           AIToolRegistry registry;
           std::string toolOutputStr;
           try {
               toolResult = registry.invoke(call.toolName, call.args);
               toolOutputStr = JsonUtil::ToString(toolResult);
               SYLAR_LOG_INFO(g_logger) << "Tool execution success: " << toolOutputStr;
           } catch (const std::exception& e) {
               toolOutputStr = "Error: " + std::string(e.what());
               SYLAR_LOG_ERROR(g_logger) << "Tool execution failed: " << e.what();
           }

           // 4. 更新上下文
           // 移除第一轮的 MCP Prompt (如果不想让 AI 记住那个复杂的 Prompt)
           messages.pop_back(); 
           // 构建包含工具结果的新 Prompt
           std::string secondPrompt = config.buildToolResultPrompt(userquestion, call.toolName, call.args, toolResult);
           messages.push_back({secondPrompt, 0});

           // 5. 准备第二轮请求 Payload
           Json::Value secondPayload = strategy->buildRequest(messages);
           secondPayload["stream"] = true;
           
           // 6. 重置累加器，准备接收最终答案
           // 注意：之前的 full_answer_text 是 JSON 指令，我们不想存入最终展示给用户的历史中
           // 或者你想保留，这取决于业务。通常只保留最终的人话回复。
           full_answer_text = ""; 
           buffer_cache = ""; // 清空 SSE 缓存

           // 7. 执行第二轮请求
           try {
               executeCurlStream(secondPayload, processStreamChunk);
           } catch (const std::exception& e) {
               SYLAR_LOG_ERROR(g_logger) << "Second round stream failed: " << e.what();
           }
           
           // 恢复 messages 状态 (移除临时的工具 Prompt)
           messages.pop_back();
       } else {
           SYLAR_LOG_INFO(g_logger) << "No tool call detected in first response.";
           // 移除第一轮的 MCP Prompt
            messages.pop_back();
       }
   } else {
       // 非 MCP 模式，移除用户消息
       // (根据你 addMessage 的逻辑，这里可能不需要移除，或者需要。
       //  通常 addMessage 已经持久化了，内存里的 messages 用完是否移除取决于你的管理策略)
       // 如果是局部变量 AIHelper，不需要 pop。如果是 Session 级的，需要维护。
       // 这里假设 messages 是用来构建请求的临时历史快照，或者 session 级的。
       // 如果是 session 级的，上面 addMessage 已经加进去了，这里不需要 pop。
       
       // 修正：如果你之前的逻辑是 messages.pop_back() 来移除临时 prompt，这里也需要保持一致
       if (enableMCP) messages.pop_back(); 
   }

   // 6. 结束
   clientSender("data: [DONE]\n\n");

   // 7. 存入数据库 (只存最终的文本回复)
   if (!full_answer_text.empty()) {
       addMessage(userid, username, false, full_answer_text, sessionid);
   }
    return {};
}

Json::Value AIHelper::request(const Json::Value& payload){
    return executeCurl(payload);
}

std::vector<std::pair<std::string, long long>> AIHelper::getMessages(){
    // int i = 0;
    // for(auto message : messages){
    //     SYLAR_LOG_INFO(g_logger) << "getMessages[" << (i++ % 2 == 0 ? "user" : "AI") << "]" << message.first;
    // }
    return messages;
}

Json::Value AIHelper::executeCurl(const Json::Value& payload){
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
        url, // 请求url
        60*1000, // 超时时间 60s
        headers, // 请求头
        payloadStr // 请求内容
    );

    // 5. 处理响应结果
    if(!http_result){
        throw std::runtime_error("HTTP request failed: result is null");
    }
    if (http_result->result != 0) { // 0 代表 OK
        throw std::runtime_error("HTTP request failed: " + http_result->error);
    }
    // 检查响应对象是否存在
    if (!http_result->response) {
        throw std::runtime_error("HTTP request failed: response is null");
    }

    std::string response_body = http_result->response->getBody();

    // 6. 将响应字符串解析回 Json::Value
    Json::Value response_json;
    if(JsonUtil::FromString(response_json, response_body)){
        return response_json;
    }else{
        throw std::runtime_error("Failed to parse JSON response: " + response_body);
    }
}

void AIHelper::executeCurlStream(const Json::Value& payload, std::function<bool(const std::string&)> streamCallback){
    // 1. 获取 URL 和 API Key
    std::string url = strategy->getApiUrl();
    std::string api_key = strategy->getApiKey();

    // 2. 准备 Headers
    std::map<std::string, std::string> headers;
    headers["Authorization"] = "Bearer " + api_key;
    headers["Content-Type"] = "application/json";
    headers["Accept"] = "text/event-stream";  // 流式输出

    // 3. 将 Json::Value 转换为字符串
    std::string payloadStr = JsonUtil::ToString(payload);

    // 可以类似sylar调用上传DoPost，这里直接调用底层DoRequestStream
    Uri::ptr uri = Uri::Create(url);
    if (!uri) {
        throw std::runtime_error("Invalid AI API URL: " + url);
    }
    http::HttpRequest::ptr req = std::make_shared<http::HttpRequest>();
    req->setMethod(http::HttpMethod::POST);
    req->setPath(uri->getPath());
    req->setQuery(uri->getQuery());
    for (auto& i : headers) {
        req->setHeader(i.first, i.second);
    }
    req->setBody(payloadStr);
    req->setHeader("Host", uri->getHost());

    // 发起 POST 请求
    auto result = http::HttpConnection::DoRequestStream(req, uri, 120000, streamCallback);

    if (!result || result->result != 0) {
        std::string err = result ? result->error : "Unknown network error";
        SYLAR_LOG_ERROR(g_logger) << "Stream request failed: " << err;
        // 构造一个错误的 SSE 发送给前端
        Json::Value errJson;
        errJson["error"] = err;
        streamCallback("data: " + JsonUtil::ToString(errJson) + "\n\n");
    }

}

// 生产者：创建描述sql的Json消息
void AIHelper::pushMessageToMysql(int userid, const std::string& username, bool is_user, const std::string& userinput, long long ms, const std::string& sessionid, std::string modeltype){
    // SQL 语句模板，使用 '?'作为占位符——消费者的sql语句
    // const std::string sql = "INSERT INTO chat_message (id, username, session_id, is_user, content, ts) "
    //                         "VALUES (?, ?, ?, ?, ?, ?)";

    // 1. 创建一个 Json::Value 对象来描述任务
    Json::Value task_payload;
    // 插入操作
    task_payload["op_type"] = "INSERT_MESSAGE"; 

    // 2. 将所有需要的参数放入一个 "data" 对象中
    Json::Value data;
    data["id"] = userid;
    data["username"] = username;
    data["session_id"] = sessionid;
    data["is_user"] = is_user;
    data["modelType"] = modeltype;
    data["content"] = userinput;
    data["ts"] = (Json::Int64)ms; // 显式转换为 Json::Int64 以保证类型正确
    task_payload["data"] = data;

    // 3. 将 Json::Value 对象序列化为字符串
    std::string message_body = JsonUtil::ToString(task_payload);
    SYLAR_LOG_INFO(g_logger) << "[" + std::to_string(userid) + "] pushMessage(insert) :" + message_body;
    // 4. 将序列化后的 JSON 字符串发布到消息队列 -- 消费者来拼接sql
    MQMgr::GetInstance()->publish("sql_queue", message_body);
}

void AIHelper::pushDeleteMessageToMysql(int userid, const std::string& sessionid){
    // 创建一个 Json::Value 对象
    Json::Value task_payload;
    // 删除操作
    task_payload["op_type"] = "DELETE_MESSAGE"; 

    Json::Value data;
    data["id"] = userid;
    data["session_id"] = sessionid;
    task_payload["data"] = data;

    // 序列化并推送
    std::string message_body = JsonUtil::ToString(task_payload);
    SYLAR_LOG_INFO(g_logger) << "[" + std::to_string(userid) + "] pushMessage(delete) :" + message_body;
    
    MQMgr::GetInstance()->publish("sql_queue", message_body);
}

