#pragma once

#include <string>
#include <unordered_map>
#include <vector>
#include <jsoncpp/json/json.h>

#include "../aiToolRegistry.h"
#include "mcp_schema.h"

// 负责把 AIToolRegistry 适配为 MCP 的 tools/list 与 tools/call
class MCPToolAdapter
{
public:
    explicit MCPToolAdapter(AIToolRegistry *registry);

    // 注册带 schema 的工具信息
    void registerToolSchema(const MCPToolSchema &schema);

    // tools/list 结果
    Json::Value listTools() const;

    // tools/call 执行；返回 content 包装；失败抛异常或返回 isError
    Json::Value callTool(const std::string &name, const Json::Value &arguments);

private:
    AIToolRegistry *registry_;
    std::unordered_map<std::string, MCPToolSchema> schemas_;
};
