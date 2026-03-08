#include "aiToolRegistry.h"
#include "sylar/log.h"
#include "sylar/util.h"
#include "sylar/uri.h"
#include "sylar/http/http_connection.h"
#include <sstream>

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

AIToolRegistry::AIToolRegistry()
{
    registerTool("get_weather", getWeather);
    registerTool("get_time", getTime);
}

void AIToolRegistry::registerTool(const std::string &name, ToolFunc func)
{
    tools_[name] = func;
}

Json::Value AIToolRegistry::invoke(const std::string &name, const Json::Value &args) const
{
    auto it = tools_.find(name);
    if (it == tools_.end())
    {
        SYLAR_LOG_ERROR(g_logger) << "Tool not found: " << name;
        return {};
    }
    return it->second(args);
}

bool AIToolRegistry::hasTool(const std::string &name) const
{
    return tools_.count(name) > 0;
}

Json::Value AIToolRegistry::getWeather(const Json::Value &args)
{
    try
    {
        // 1. 参数校验
        std::string city = JsonUtil::GetString(args, "city");
        if (city.empty())
        {
            throw std::invalid_argument("Missing required parameter: city");
        }

        // 2. URL 编码城市名称
        std::string encodedCity = StringUtil::UrlEncode(city);

        // 3. 构造请求 URL 字符串
        // Use HTTP to avoid potential SSL handshake stalls in constrained environments
        std::string url_str = "https://wttr.in/" + encodedCity + "?format=3&lang=zh";

        // 4.解析 URL 字符串为 Uri 对象, 验证URL格式
        Uri::ptr uri = Uri::Create(url_str);
        if (!uri)
        {
            throw std::runtime_error("Failed to parse URL: " + url_str);
        }

        // 5. 发起 GET 请求
        auto result = http::HttpConnection::DoGet(uri, 20000); // 10秒超时，兼容慢速网络

        // 6. 检查执行结果
        if (!result)
        {
            throw std::runtime_error("HTTP request failed: result object is null");
        }
        if (result->result != (int)http::HttpResult::Error::OK)
        {
            throw std::runtime_error("HTTP request failed: " + result->error);
        }
        if (!result->response)
        {
            throw std::runtime_error("HTTP request failed: response object is null");
        }
        if (result->response->getStatus() != http::HttpStatus::OK)
        {
            throw std::runtime_error("API server returned non-OK status: " + std::to_string((int)result->response->getStatus()));
        }

        // 7. 构造成功的 JSON 响应
        Json::Value success;
        success["city"] = city;
        success["weather"] = result->response->getBody();
        return success;
    }
    catch (const std::exception &e)
    {
        SYLAR_LOG_ERROR(g_logger) << "getWeather tool failed: " << e.what();
        Json::Value err;
        err["error"] = e.what();
        return err;
    }
}

Json::Value AIToolRegistry::getTime(const Json::Value &args)
{
    std::string time_str = Time2Str(time(0), "%Y-%m-%d %H:%M:%S");
    Json::Value result;
    result["time"] = time_str;
    return result;
}