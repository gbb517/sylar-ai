#include "mcp_stdio_server.h"
#include "sylar/log.h"
#include "sylar/util/json_util.h"
#include <iostream>
#include <chrono>

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

namespace
{
    constexpr int PARSE_ERROR = -32700;
    constexpr int INVALID_REQUEST = -32600;
    constexpr int METHOD_NOT_FOUND = -32601;
    constexpr int INVALID_PARAMS = -32602;
    constexpr int INTERNAL_ERROR = -32603;
}

MCPStdIOServer::MCPStdIOServer(std::shared_ptr<MCPToolAdapter> tool_adapter)
    : tool_adapter_(std::move(tool_adapter))
{
}

void MCPStdIOServer::run()
{
    std::string line;
    while (std::getline(std::cin, line))
    {
        if (line.empty())
        {
            continue;
        }
        Json::Value req_json;
        Json::Value resp;
        auto start = std::chrono::steady_clock::now();
        try
        {
            if (!JsonUtil::FromString(req_json, line))
            {
                resp = makeError(Json::nullValue, PARSE_ERROR, "invalid json");
            }
            else
            {
                resp = handleRequest(req_json);
            }
        }
        catch (const std::exception &e)
        {
            SYLAR_LOG_ERROR(g_logger) << "MCP stdio server fatal: " << e.what();
            resp = makeError(Json::nullValue, INTERNAL_ERROR, e.what());
        }

        // 输出
        std::string out = JsonUtil::ToString(resp);
        std::cout << out << std::endl;

        auto end = std::chrono::steady_clock::now();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
        SYLAR_LOG_DEBUG(g_logger) << "Handled request in " << ms << " ms";
    }
}

Json::Value MCPStdIOServer::handleRequest(const Json::Value &req)
{
    Json::Value id = req.isMember("id") ? req["id"] : Json::nullValue;

    if (!req.isObject() || !req.isMember("method") || !req["method"].isString())
    {
        return makeError(id, INVALID_REQUEST, "missing method");
    }

    const std::string method = req["method"].asString();
    Json::Value params = req.isMember("params") ? req["params"] : Json::Value();

    try
    {
        if (method == "initialize")
        {
            Json::Value result(Json::objectValue);
            result["protocolVersion"] = "2024-11-05";
            result["capabilities"] = Json::Value(Json::objectValue);
            return makeResult(id, result);
        }
        if (method == "ping")
        {
            return makeResult(id, Json::Value(Json::objectValue));
        }
        if (method == "tools/list")
        {
            Json::Value result = tool_adapter_->listTools();
            return makeResult(id, result);
        }
        if (method == "tools/call")
        {
            if (!params.isObject())
            {
                return makeError(id, INVALID_PARAMS, "params must be object");
            }
            if (!params.isMember("name") || !params["name"].isString())
            {
                return makeError(id, INVALID_PARAMS, "missing name");
            }
            std::string name = params["name"].asString();
            Json::Value arguments = params.isMember("arguments") ? params["arguments"] : Json::Value(Json::objectValue);
            Json::Value result = tool_adapter_->callTool(name, arguments);
            return makeResult(id, result);
        }
        return makeError(id, METHOD_NOT_FOUND, "method not found: " + method);
    }
    catch (const std::invalid_argument &e)
    {
        return makeError(id, INVALID_PARAMS, e.what());
    }
    catch (const std::exception &e)
    {
        return makeError(id, INTERNAL_ERROR, e.what());
    }
}

Json::Value MCPStdIOServer::makeError(const Json::Value &id, int code, const std::string &message, const Json::Value &data) const
{
    Json::Value err(Json::objectValue);
    err["code"] = code;
    err["message"] = message;
    if (!data.isNull())
    {
        err["data"] = data;
    }
    Json::Value resp(Json::objectValue);
    resp["jsonrpc"] = "2.0";
    resp["id"] = id;
    resp["error"] = err;
    return resp;
}

Json::Value MCPStdIOServer::makeResult(const Json::Value &id, const Json::Value &result) const
{
    Json::Value resp(Json::objectValue);
    resp["jsonrpc"] = "2.0";
    resp["id"] = id;
    resp["result"] = result.isNull() ? Json::Value(Json::objectValue) : result;
    return resp;
}
