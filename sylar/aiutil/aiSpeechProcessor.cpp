#include "sylar/aiutil/aiSpeechProcessor.h"
#include "sylar/http/http_connection.h"
#include "sylar/log.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

AISpeechProcessor::AISpeechProcessor(const std::string& clientid, const std::string& clientsecret, 
                                    const std::string& cuid)
    : m_clientId(clientid), m_clientSecret(clientsecret), m_cuid(cuid){
}

bool AISpeechProcessor::init(){
    m_token = getAccessToken();
    if(m_token.empty()){
        SYLAR_LOG_ERROR(g_logger) << "Failed to get Baidu AI Access Token.";
        return false;
    }
    SYLAR_LOG_INFO(g_logger) << "Baidu AI Access Token acquired successfully.";
    return true;
}

std::string AISpeechProcessor::getAccessToken(){
    std::string url = "https://aip.baidubce.com/oauth/2.0/token";
    std::string body = "grant_type=client_credentials&client_id="+m_clientId+"&client_secret="+m_clientSecret;

    std::map<std::string, std::string> headers;
    headers["Content-Type"] = "application/x-www-form-urlencoded";
    headers["Accept"] = "application/json";

    auto result = http::HttpConnection::DoPost(url, 10000, headers, body); // 10s超时

    if (!result || result->result != 0 || !result->response) {
        SYLAR_LOG_ERROR(g_logger) << "getAccessToken failed. " 
                                  << (result ? result->error : "result is null");
        return "";
    }

    Json::Value resp_json;
    if(!JsonUtil::FromString(resp_json, result->response->getBody())){
        SYLAR_LOG_ERROR(g_logger) << "Failed to parse access token response: "
                                  << result->response->getBody();
        return "";
    }

    return JsonUtil::GetString(resp_json, "access_token");
}

std::string AISpeechProcessor::recognize(const std::string& speechData, const std::string& format,
                                        int rate, int channel){
    if(m_token.empty()){
        SYLAR_LOG_ERROR(g_logger) << "Access token is empty. Please init() first.";
        return "";
    }    
    
    std::string url = "https://vop.baidu.com/server_api";

    // 构造json
    Json::Value body;
    body["format"] = format;
    body["rate"] = rate;
    body["channel"] = channel;
    body["cuid"] = m_cuid;
    body["token"] = m_token;
    body["len"] = (Json::Int64)speechData.size();
    body["speech"] = speechData; // speechData 是 base64 编码后的

    std::map<std::string, std::string> headers;
    headers["Content-Type"] = "application/json";
    headers["Accept"] = "application/json";

    // 发送语言
    auto result = http::HttpConnection::DoPost(url, 10000, headers, JsonUtil::ToString(body)); // 10s超时
    if (!result || result->result != 0 || !result->response) {
        SYLAR_LOG_ERROR(g_logger) << "recognize failed. " 
                                  << (result ? result->error : "result is null");
        return "";
    }

    Json::Value resp_json;
    if(!JsonUtil::FromString(resp_json, result->response->getBody())){
        SYLAR_LOG_ERROR(g_logger) << "Failed to parse recognize response: " 
                                  << result->response->getBody();
        return "";
    }
    if (resp_json.isMember("result") && resp_json["result"].isArray() && !resp_json["result"].empty()) {
        return resp_json["result"][0].asString();
    }

    SYLAR_LOG_WARN(g_logger) << "Recognize failed, response: " << result->response->getBody();
    return "";
}

// （创建任务 -> 轮询 -> 返回 speech_url）
std::string AISpeechProcessor::synthesize(const std::string& text, const std::string& format,
                                          const std::string& lang, int speed, int pitch, int volume){
    if (m_token.empty()) {
        SYLAR_LOG_ERROR(g_logger) << "Access token is empty. Please init() first.";
        return "";
    }                           
    // 1. 创建合成任务       
    std::string create_url = "https://aip.baidubce.com/rpc/2.0/tts/v1/create?access_token=" + m_token;

    Json::Value create_body;
    create_body["text"] = text;
    create_body["format"] = format;
    create_body["lang"] = lang;
    create_body["speed"] = speed;
    create_body["pitch"] = pitch;
    create_body["volume"] = volume;
    create_body["enable_subtitle"] = 0;

    std::map<std::string, std::string> headers;
    headers["Content-Type"] = "application/json";
    headers["Accept"] = "application/json";

    auto create_result = http::HttpConnection::DoPost(create_url, 10000, headers, JsonUtil::ToString(create_body));
    if (!create_result || create_result->result != 0 || !create_result->response) {
        SYLAR_LOG_ERROR(g_logger) << "synthesize create task failed. " 
                                  << (create_result ? create_result->error : "result is null");
        return "";
    }

    Json::Value create_resp_json;
    if(!JsonUtil::FromString(create_resp_json, create_result->response->getBody())){
        SYLAR_LOG_ERROR(g_logger) << "Failed to parse create task response: "
                                  << create_result->response->getBody();
        return "";
    }

    // 解析 task_id
    std::string task_id;
    // 先找 "task_id"
    task_id = JsonUtil::GetString(create_resp_json, "task_id");
    if(task_id.empty()){
        // 再找 tasks_info[0]
        if (create_resp_json.isMember("tasks_info") && 
            create_resp_json["tasks_info"].isArray() &&
            !create_resp_json["tasks_info"].empty()){
            task_id = JsonUtil::GetString(create_resp_json["tasks_info"][0], "task_id");
        }
    }
    if(task_id.empty()){
        SYLAR_LOG_ERROR(g_logger) << "Failed to get task_id from create task response: " 
                                  << create_result->response->getBody();
        return "";
    }

    // 2. 轮询查询任务状态
    std::string speech_url;
    std::string query_url = "https://aip.baidubce.com/rpc/2.0/tts/v1/query?access_token=" + m_token;

    Json::Value query_body;
    query_body["task_ids"].append(task_id);
    // 轮询
    const int max_loops = 60; // 最多等 60 秒
    for(int i = 0; i < max_loops; i++){
        // 定时器睡眠 1 s
        if(i > 0) sleep(1);

        auto query_result = http::HttpConnection::DoPost(query_url, 10000, headers, JsonUtil::ToString(query_body));
        // 未完成
        if (!query_result || query_result->result != 0 || !query_result->response) {
            SYLAR_LOG_WARN(g_logger) << "synthesize query task failed. " 
                                     << (query_result ? query_result->error : "result is null");
            continue; // 继续轮询
        }
        // 已完成，获取结果
        Json::Value query_resp_json;
        if(!JsonUtil::FromString(query_resp_json, query_result->response->getBody())){
            SYLAR_LOG_WARN(g_logger) << "Failed to parse query task response: " 
                                     << query_result->response->getBody();
            continue;
        }
        if (query_resp_json.isMember("tasks_info") && query_resp_json["tasks_info"].isArray() 
            && !query_resp_json["tasks_info"].empty()){
            const auto& task_info = query_resp_json["tasks_info"][0];
            std::string status = JsonUtil::GetString(task_info, "task_status");

            // 成功返回 url
            if(status == "Success" && task_info.isMember("task_result")){
                speech_url = JsonUtil::GetString(task_info["task_result"], "speech_url");
                break;
            }
        }
    }

    return speech_url;
}

// 创建任务->注册io任务等待可读->返回url
std::string AISpeechProcessor::synthesize_short(const std::string& text, int speed, int pitch, int volume, int person){
    if (m_token.empty()) {
        // 尝试懒加载 token
        if (!init()) {
            return "";
        }
    }

    // 百度标准短文本 TTS 接口 (支持 GET)
    // 只要把参数拼在 URL 后面，浏览器就能直接播放
    std::stringstream ss;
    ss << "http://tsn.baidu.com/text2audio";
    ss << "?tex=" << StringUtil::UrlEncode(text); // 必须编码
    ss << "&tok=" << m_token;         // 必填
    ss << "&cuid=" << m_cuid;         // 必填
    ss << "&ctp=1";                   // 客户端类型
    ss << "&lan=zh";                  // 语言
    ss << "&spd=" << speed;           // 语速
    ss << "&pit=" << pitch;           // 音调
    ss << "&vol=" << volume;          // 音量
    ss << "&per=" << person;          // 发音人 (0:女, 1:男, 3:逍遥, 4:丫丫)
    
    // aue=3 代表 mp3 格式
    ss << "&aue=3"; 

    // 直接返回这个长链接
    return ss.str();
}