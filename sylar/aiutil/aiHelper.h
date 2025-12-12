#pragma once
#include <string>
#include <vector>
#include <utility>
#include <curl/curl.h>
#include <iostream>
#include <sstream>
#include <memory>
#include <functional>

#include "sylar/util/json_util.h"
#include "sylar/db/mysql.h"

#include "aiConfig.h"
#include "aiFactory.h"
#include "aiToolRegistry.h"

// 封装curl访问阿里模型
class AIHelper{
public:
    typedef std::shared_ptr<AIHelper> ptr;

    // 初始化API Key
    AIHelper();

    void setStrategy(AIStrategy::ptr strat);

    // 添加消息
    void addMessage(int userid, const std::string& username, bool is_user, const std::string& userinput, const std::string& sessionid);

    // 恢复消息
    void restoreMessage(const std::string& userinput, long long ms);

    // 发送聊天消息，返回AI的响应内容
    // messages: [{"role":"system","content":"..."}, {"role":"user","content":"..."}]
    std::string chat(int userid, const std::string& username, const std::string& sessionid, const std::string& userquestion, const std::string& modeltype);

    // 返回流式输出 SSE 内容
    std::string chatStream(int userid, const std::string& username, const std::string& sessionid, const std::string& userquestion, const std::string& modeltype, std::function<bool(const std::string&)> clientSender);

    // 发送自定义请求
    Json::Value request(const Json::Value& payload);

    // 获取消息
    std::vector<std::pair<std::string, long long>> getMessages();

    // 加入到mysql的接口（提供加入到线程池的接口，线程池做异步mysql更新操作）
    static void pushMessageToMysql(int userid, const std::string& username, bool is_user, const std::string& userinput, long long ms, const std::string& sessionid, std::string modeltype);

    // 发送删除会话sql
    static void pushDeleteMessageToMysql(int userid, const std::string& sessionid);

    // 获取模型类型名称
    std::string getModelType() const { 
        if(!m_modelType.empty()){
            if(m_modelType == "1") {
                return "阿里百炼";
            } 
            else if(m_modelType == "2"){
                return "豆包";
            }
            else if(m_modelType == "3"){
                return "阿里百炼RAG";
            }
            else if(m_modelType == "4"){
                return "阿里百炼Mcp";
            }else{
                return m_modelType;
            }
        }
        return "阿里百炼";
    }
    void setModelType(std::string model) { m_modelType = model; }
    //std::string AIHelper::getModelType() const{
    //     if(strategy){
    //         std::string mode_type = strategy->getModel();
    //         if(mode_type == "qwen-plus") {
    //             return "阿里百炼";
    //         } 
    //         else if(mode_type == "doubao-seed-1-6-thinking-250715"){
    //             return "豆包";
    //         }
    //         else if(mode_type == "qwen-plus-RAG"){
    //             return "阿里百炼RAG";
    //         }
    //         else if(mode_type == "qwen-plus-Mcp"){
    //             return "阿里百炼Mcp";
    //         }
    //     }
    //     return "阿里百炼";
    // }

private:
    // std::string escapeString(const std::string& input);

    // 执行curl请求，返回原始JSON
    Json::Value executeCurl(const Json::Value& payload);

    // 流式 HTTP 请求，streamCallback 数据回调，每收到一段 body 数据调用一次。
    void executeCurlStream(const Json::Value& payload, std::function<bool(const std::string&)> streamCallback);

private:
    /// 模型
    AIStrategy::ptr strategy;

    std::string m_modelType = "1"; // 默认 阿里百炼

    //一个用户针对一个AIHelper，messages存放用户的历史对话
    //偶数下标代表用户的信息，奇数下标是ai返回的内容
    //后者代表时间戳
    std::vector<std::pair<std::string, long long>> messages;
};