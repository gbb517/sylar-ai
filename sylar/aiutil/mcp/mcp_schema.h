#pragma once

#include <string>
#include <unordered_map>
#include <vector>
#include <optional>
#include <utility>
#include <jsoncpp/json/json.h>

// 轻量 Schema 定义与校验，避免引入额外依赖
struct MCPParamSchema
{
    std::string name;
    std::string type; // string, number, boolean, object, array
    std::string description;
    bool required{true};
    std::optional<Json::Value> defaultValue;
};

struct MCPToolSchema
{
    std::string name;
    std::string description;
    std::vector<MCPParamSchema> params;
};

// 将 MCPToolSchema 转为 JSON Schema 片段（符合 MCP tools/list inputSchema 要求）
Json::Value ToJsonSchema(const MCPToolSchema &schema);

// 按 schema 校验调用参数，失败返回 false 并给出错误信息
bool ValidateArguments(const Json::Value &args, const MCPToolSchema &schema, std::string &error_msg);
