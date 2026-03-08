#pragma once

#include <memory>
#include <string>
#include <jsoncpp/json/json.h>

#include "mcp_tool_adapter.h"

// 轻量本地 MCP 客户端，直接复用进程内的工具适配器
class MCPLocalClient
{
public:
    static MCPLocalClient CreateDefault();

    explicit MCPLocalClient(std::shared_ptr<MCPToolAdapter> adapter);

    Json::Value listTools();
    Json::Value callTool(const std::string &name, const Json::Value &args);

private:
    std::shared_ptr<MCPToolAdapter> adapter_;
};
