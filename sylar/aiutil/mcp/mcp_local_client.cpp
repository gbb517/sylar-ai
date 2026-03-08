#include "mcp_local_client.h"
#include "../aiToolRegistry.h"
#include "mcp_schema.h"
#include "sylar/util/json_util.h"

namespace
{
    std::shared_ptr<MCPToolAdapter> BuildDefaultAdapter()
    {
        auto registry = std::make_shared<AIToolRegistry>();
        auto adapter = std::make_shared<MCPToolAdapter>(registry.get());

        MCPToolSchema weather;
        weather.name = "get_weather";
        weather.description = "Get weather by city";
        weather.params = {
            {"city", "string", "City name", true, std::nullopt}};
        adapter->registerToolSchema(weather);

        MCPToolSchema now;
        now.name = "get_time";
        now.description = "Get current time";
        now.params = {};
        adapter->registerToolSchema(now);

        return adapter;
    }
}

MCPLocalClient MCPLocalClient::CreateDefault()
{
    return MCPLocalClient(BuildDefaultAdapter());
}

MCPLocalClient::MCPLocalClient(std::shared_ptr<MCPToolAdapter> adapter)
    : adapter_(std::move(adapter)) {}

Json::Value MCPLocalClient::listTools()
{
    return adapter_->listTools();
}

Json::Value MCPLocalClient::callTool(const std::string &name, const Json::Value &args)
{
    return adapter_->callTool(name, args);
}
