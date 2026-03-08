#include "sylar/aiutil/aiToolRegistry.h"
#include "sylar/aiutil/mcp/mcp_tool_adapter.h"
#include "sylar/aiutil/mcp/mcp_schema.h"
#include "sylar/aiutil/mcp/mcp_stdio_server.h"
#include "sylar/log.h"
#include "sylar/env.h"
#include "sylar/util/json_util.h"
#include "sylar/config.h"

#include <fstream>
#include <vector>

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

static bool LoadSchemasFromFile(const std::string &path, std::vector<MCPToolSchema> &out)
{
    std::ifstream ifs(path);
    if (!ifs.is_open())
    {
        return false;
    }
    Json::Value root;
    if (!(ifs >> root) || !root.isArray())
    {
        SYLAR_LOG_ERROR(g_logger) << "Invalid mcp_tools.json format";
        return false;
    }
    for (const auto &item : root)
    {
        if (!item.isObject() || !item.isMember("name"))
        {
            continue;
        }
        MCPToolSchema s;
        s.name = JsonUtil::GetString(item, "name", "");
        s.description = JsonUtil::GetString(item, "desc", "");
        if (item.isMember("params") && item["params"].isArray())
        {
            for (const auto &p : item["params"])
            {
                MCPParamSchema ps;
                ps.name = JsonUtil::GetString(p, "name", "");
                ps.type = JsonUtil::GetString(p, "type", "string");
                ps.description = JsonUtil::GetString(p, "desc", "");
                ps.required = p.isMember("required") ? p["required"].asBool() : true;
                if (p.isMember("default"))
                {
                    ps.defaultValue = p["default"];
                }
                if (!ps.name.empty())
                {
                    s.params.push_back(ps);
                }
            }
        }
        if (!s.name.empty())
        {
            out.push_back(std::move(s));
        }
    }
    return true;
}

int main(int argc, char *argv[])
{
    // Disable stdout logging to keep MCP stdio protocol clean
    auto root_logger = SYLAR_LOG_ROOT();
    root_logger->clearAppenders();
    g_logger->clearAppenders();

    // 1) 准备工具注册表（含实际实现）
    AIToolRegistry registry;

    // 2) 构造适配器并注册 schema（优先读取配置，其次默认）
    auto adapter = std::make_shared<MCPToolAdapter>(&registry);

    std::vector<MCPToolSchema> schemas;

    EnvMgr::GetInstance()->init(argc, argv);
    Config::LoadFromConfDir(EnvMgr::GetInstance()->getConfigPath());
    std::string cfg_path = EnvMgr::GetInstance()->getConfigPath() + "/mcp_tools.json";

    if (!LoadSchemasFromFile(cfg_path, schemas))
    {
        SYLAR_LOG_WARN(g_logger) << "Load mcp_tools.json failed, use default schemas";
        MCPToolSchema weather;
        weather.name = "get_weather";
        weather.description = "Get weather by city";
        weather.params = {{"city", "string", "City name", true, std::nullopt}};
        schemas.push_back(weather);

        MCPToolSchema now;
        now.name = "get_time";
        now.description = "Get current time";
        schemas.push_back(now);
    }

    for (const auto &s : schemas)
    {
        adapter->registerToolSchema(s);
    }

    // 3) 启动 stdio server
    MCPStdIOServer server(adapter);
    SYLAR_LOG_INFO(g_logger) << "MCP stdio server started";
    server.run();
    SYLAR_LOG_INFO(g_logger) << "MCP stdio server stopped";
    return 0;
}
