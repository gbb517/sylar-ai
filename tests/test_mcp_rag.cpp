#include "sylar/aiutil/mcp/mcp_schema.h"
#include "sylar/aiutil/mcp/rag/tool_retriever.h"
#include "sylar/util/json_util.h"
#include "sylar/log.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <cstdlib>

using namespace mcp::rag;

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

static std::string BuildToolText(const MCPToolSchema &schema)
{
    std::ostringstream oss;
    oss << "Tool: " << schema.name << "\n";
    oss << "Description: " << schema.description << "\n";
    if (!schema.params.empty())
    {
        oss << "Parameters: ";
        for (size_t i = 0; i < schema.params.size(); ++i)
        {
            const auto &p = schema.params[i];
            oss << p.name;
            if (!p.description.empty())
            {
                oss << " (" << p.description << ")";
            }
            if (i + 1 < schema.params.size())
            {
                oss << ", ";
            }
        }
    }
    return oss.str();
}

static std::vector<MCPToolSchema> LoadOrDefaultSchemas(const std::string &cfg_dir)
{
    std::vector<MCPToolSchema> schemas;
    std::string path = cfg_dir + "/mcp_tools.json";
    if (!LoadSchemasFromFile(path, schemas))
    {
        SYLAR_LOG_WARN(g_logger) << "Load mcp_tools.json failed, use default";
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
    return schemas;
}

static Json::Value ToFunctionCalling(const std::vector<RetrievedTool> &results)
{
    Json::Value arr(Json::arrayValue);
    for (const auto &r : results)
    {
        Json::Value f(Json::objectValue);
        f["name"] = r.name;
        f["description"] = r.description;
        if (!r.input_schema.empty())
        {
            Json::Value schema;
            if (JsonUtil::FromString(schema, r.input_schema))
            {
                f["parameters"] = schema;
            }
        }
        f["score"] = r.relevance_score;
        arr.append(f);
    }
    return arr;
}

int main(int argc, char *argv[])
{
    std::string cfg_dir = "/root/sylar/sylar/conf"; // default when run from repo root
    int top_k = 1;
    if (argc >= 2)
    {
        cfg_dir = argv[1];
    }
    if (argc >= 3)
    {
        top_k = std::atoi(argv[2]);
        if (top_k <= 0)
        {
            top_k = 3;
        }
    }

    auto schemas = LoadOrDefaultSchemas(cfg_dir);

    // Configure embedding service (API key from env or embedding_config default)
    RetrieverConfig rcfg;
    rcfg.top_k = top_k;
    rcfg.similarity_threshold = 0.0f; // keep all, sorted by similarity
    rcfg.cache_config.max_size = 512;
    rcfg.cache_config.ttl_seconds = 3600;
    // Try load API key from env if empty
    if (rcfg.embedding_config.api_key.empty())
    {
        rcfg.embedding_config.loadApiKeyFromEnv();
    }
    if (!rcfg.embedding_config.validate())
    {
        SYLAR_LOG_ERROR(g_logger) << "EmbeddingConfig invalid. Set DASHSCOPE_API_KEY env (or api_key in code).";
        return 1;
    }

    ToolRetriever retr(rcfg);
    if (!retr.initialize())
    {
        SYLAR_LOG_ERROR(g_logger) << "ToolRetriever init failed";
        return 1;
    }
    retr.indexSchemas(schemas);

    std::cout << "Indexed tools: " << retr.getIndexSize() << "\n";
    std::cout << "Enter user query (Ctrl+D to exit):" << std::endl;
    std::string line;
    while (std::getline(std::cin, line))
    {
        if (line.empty())
        {
            continue;
        }
        auto results = retr.retrieve(line, top_k);
        Json::Value fc = ToFunctionCalling(results);
        std::cout << "Top-" << top_k << " tools (function-calling JSON):\n";
        std::cout << JsonUtil::ToString(fc) << std::endl;
        std::cout << "-----" << std::endl;
    }
    return 0;
}
