#pragma once

#include <string>
#include <memory>
#include <jsoncpp/json/json.h>

#include "mcp_tool_adapter.h"

// 轻量 stdio MCP Server：读取 stdin 的 JSON-RPC 请求，写 stdout 响应
class MCPStdIOServer
{
public:
    explicit MCPStdIOServer(std::shared_ptr<MCPToolAdapter> tool_adapter);

    // 进入阻塞循环，直到 EOF / shutdown
    void run();

private:
    Json::Value handleRequest(const Json::Value &req);
    Json::Value makeError(const Json::Value &id, int code, const std::string &message, const Json::Value &data = Json::Value()) const;
    Json::Value makeResult(const Json::Value &id, const Json::Value &result) const;

private:
    std::shared_ptr<MCPToolAdapter> tool_adapter_;
};
