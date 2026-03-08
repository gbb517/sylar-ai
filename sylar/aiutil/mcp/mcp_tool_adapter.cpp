#include "mcp_tool_adapter.h"
#include "sylar/log.h"
#include "sylar/util/json_util.h"
#include <sstream>

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

MCPToolAdapter::MCPToolAdapter(AIToolRegistry *registry)
    : registry_(registry)
{
}

void MCPToolAdapter::registerToolSchema(const MCPToolSchema &schema)
{
    schemas_[schema.name] = schema;
}

Json::Value MCPToolAdapter::listTools() const
{
    Json::Value tools(Json::arrayValue);
    for (const auto &[name, schema] : schemas_)
    {
        Json::Value t(Json::objectValue);
        t["name"] = schema.name;
        t["description"] = schema.description;
        t["inputSchema"] = ToJsonSchema(schema);
        tools.append(t);
    }
    Json::Value out(Json::objectValue);
    out["tools"] = tools;
    return out;
}

Json::Value MCPToolAdapter::callTool(const std::string &name, const Json::Value &arguments)
{
    auto it = schemas_.find(name);
    if (it == schemas_.end())
    {
        throw std::runtime_error("tool not found: " + name);
    }
    std::string err;
    if (!ValidateArguments(arguments, it->second, err))
    {
        throw std::invalid_argument(err);
    }

    Json::Value result = registry_->invoke(name, arguments);

    // 封装 content 为文本输出；若是对象则格式化
    std::string text;
    if (result.isString())
    {
        text = result.asString();
    }
    else
    {
        Json::StreamWriterBuilder builder;
        builder["indentation"] = "  ";
        text = Json::writeString(builder, result);
    }

    Json::Value content(Json::arrayValue);
    Json::Value item(Json::objectValue);
    item["type"] = "text";
    item["text"] = text;
    content.append(item);

    Json::Value out(Json::objectValue);
    out["isError"] = false;
    out["content"] = content;
    return out;
}
