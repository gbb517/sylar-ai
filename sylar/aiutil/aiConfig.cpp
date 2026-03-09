#include "aiConfig.h"
#include "sylar/log.h"
#include "sylar/env.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

bool AIConfig::loadFromFile(const std::string &path)
{

    std::ifstream file(EnvMgr::GetInstance()->getConfigPath() + path);
    if (!file.is_open())
    {
        SYLAR_LOG_ERROR(g_logger) << "[AIConfig] Unable to open configuration file: " << EnvMgr::GetInstance()->getConfigPath() + path;
        return false;
    }
    Json::Value j;
    file >> j;

    // Parsing templates
    promptTemplate_ = JsonUtil::GetString(j, "prompt_template", "");
    if (promptTemplate_ == "")
    {
        SYLAR_LOG_ERROR(g_logger) << "[AIConfig] prompt_template is missing";
        return false;
    }

    // List of parsing tools
    if (j.isMember("tools") && j["tools"].isArray())
    {
        for (auto &tool : j["tools"])
        {
            AITool t;
            // 获取 "name" 和 "desc"
            t.name = JsonUtil::GetString(tool, "name", "");
            t.desc = JsonUtil::GetString(tool, "desc", "");
            if (tool.isMember("params") && tool["params"].isObject())
            {
                Json::Value &params_json = tool["params"];
                // 遍历所有键
                for (auto &key : params_json.getMemberNames())
                {
                    t.params[key] = params_json[key].asString();
                    // if(val.isString()){
                    //     t.params[key] = val.asString();
                    // }
                }
            }
            tools_.push_back(std::move(t));
        }
    }
    return true;
}

std::string AIConfig::buildToolList() const
{
    std::ostringstream oss;
    for (auto &t : tools_)
    {
        oss << t.name << "(";
        bool first = true;
        for (auto &[key, val] : t.params)
        {
            if (!first)
                oss << ", ";
            oss << key;
            first = false;
        }
        oss << ") -> " << t.desc << "\n";
    }
    return oss.str();
}

std::string AIConfig::buildPrompt(const std::string &userInput) const
{
    return buildPromptWithToolList(userInput, buildToolList());
}

std::string AIConfig::buildPromptWithToolList(const std::string &userInput, const std::string &toolListText) const
{
    std::string result = promptTemplate_;
    result = std::regex_replace(result, std::regex("\\{user_input\\}"), userInput);
    result = std::regex_replace(result, std::regex("\\{tool_list\\}"), toolListText);
    return result;
}

AIToolCall AIConfig::parseAIResponse(const std::string &response) const
{
    AIToolCall result;
    try
    {
        // 解析为json
        Json::Value j;
        if (JsonUtil::FromString(j, response) && j.isMember("tool") && j["tool"].isString())
        {
            result.toolName = JsonUtil::GetString(j, "tool");
            if (j.isMember("args") && j["args"].isObject())
            {
                result.args = j["args"];
            }
            result.isToolCall = true;
        }
    }
    catch (...)
    {
        // Not JSON, directly return text response
        result.isToolCall = false;
    }
    return result;
}

std::string AIConfig::buildToolResultPrompt(
    const std::string &userInput,
    const std::string &toolname,
    const Json::Value &toolargs,
    const Json::Value &toolresult) const
{
    std::ostringstream oss;
    oss << "下面是用户说的话：" << userInput << "\n"
        << "我刚才调用了工具 [" << toolname << "] ，参数为："
        << JsonUtil::ToString(toolargs) << "\n"
        << "工具返回的结果如下：\n";
    // 带缩进的 JSON 字符串
    Json::StyledWriter styled_writer;
    oss << styled_writer.write(toolresult)
        << "请根据以上信息，用自然语言回答用户。";
    return oss.str();
}