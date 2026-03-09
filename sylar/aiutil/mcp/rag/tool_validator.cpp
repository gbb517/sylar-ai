#include "tool_validator.h"
#include "sylar/log.h"
#include <jsoncpp/json/json.h>
#include <chrono>
#include <future>

namespace mcp
{
    namespace rag
    {

        namespace
        {
            static Logger::ptr g_logger = SYLAR_LOG_NAME("system");
        }

        ToolValidator::ToolValidator(const ValidatorConfig &config)
            : config_(config)
        {
        }

        ValidationResult ToolValidator::validate(const RetrievedTool &tool)
        {
            ValidationResult result;
            result.tool_name = tool.name;
            auto start = std::chrono::steady_clock::now();

            if (!tool_call_func_)
            {
                result.is_valid = true;
                return result;
            }

            try
            {
                auto queries = generateTestQueries(tool);
                if (queries.empty())
                {
                    result.is_valid = true;
                }

                for (const auto &q : queries)
                {
                    auto fut = std::async(std::launch::async, [this, &tool, &q]()
                                          { return executeTestQuery(tool.name, q); });
                    auto status = fut.wait_for(std::chrono::milliseconds(config_.timeout_ms));
                    if (status == std::future_status::timeout)
                    {
                        SYLAR_LOG_WARN(g_logger) << "Validation timeout for tool: " << tool.name;
                        result.is_valid = config_.treat_timeout_as_valid;
                        if (!result.is_valid)
                        {
                            result.error_message = "timeout";
                        }
                        break;
                    }
                    bool ok = fut.get();
                    if (!ok)
                    {
                        result.is_valid = false;
                        result.error_message = "test query failed";
                        break;
                    }
                    result.is_valid = true;
                }
            }
            catch (const std::exception &e)
            {
                result.is_valid = false;
                result.error_message = e.what();
                SYLAR_LOG_ERROR(g_logger) << "Validation error: " << e.what();
            }

            auto end = std::chrono::steady_clock::now();
            result.duration_ms = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
            return result;
        }

        std::vector<ValidationResult> ToolValidator::validateBatch(const std::vector<RetrievedTool> &tools)
        {
            std::vector<ValidationResult> out;
            out.reserve(tools.size());
            for (const auto &t : tools)
            {
                out.push_back(validate(t));
            }
            return out;
        }

        std::vector<RetrievedTool> ToolValidator::filterInvalid(const std::vector<RetrievedTool> &tools)
        {
            auto results = validateBatch(tools);
            std::vector<RetrievedTool> valid;
            for (size_t i = 0; i < tools.size(); ++i)
            {
                if (results[i].is_valid)
                {
                    valid.push_back(tools[i]);
                }
                else
                {
                    SYLAR_LOG_INFO(g_logger) << "Filtered tool: " << tools[i].name
                                             << " reason: " << results[i].error_message;
                }
            }
            return valid;
        }

        std::vector<std::string> ToolValidator::generateTestQueries(const RetrievedTool &tool)
        {
            std::vector<std::string> queries;
            if (!tool.input_schema.empty())
            {
                Json::Value schema;
                if (Json::Reader().parse(tool.input_schema, schema) && schema.isMember("properties"))
                {
                    Json::Value params(Json::objectValue);
                    const auto &props = schema["properties"];
                    int count = 0;
                    for (const auto &key : props.getMemberNames())
                    {
                        const auto &prop = props[key];
                        std::string type = prop.get("type", "string").asString();
                        if (type == "string")
                        {
                            params[key] = "test";
                        }
                        else if (type == "number" || type == "integer")
                        {
                            params[key] = 1;
                        }
                        else if (type == "boolean")
                        {
                            params[key] = true;
                        }
                        else if (type == "array")
                        {
                            params[key] = Json::Value(Json::arrayValue);
                        }
                        else if (type == "object")
                        {
                            params[key] = Json::Value(Json::objectValue);
                        }
                        if (++count >= config_.max_test_queries)
                        {
                            break;
                        }
                    }
                    if (!params.empty())
                    {
                        queries.push_back(params.toStyledString());
                    }
                }
            }
            if (queries.empty())
            {
                queries.push_back("{}");
            }
            if (static_cast<int>(queries.size()) > config_.max_test_queries)
            {
                queries.resize(config_.max_test_queries);
            }
            return queries;
        }

        bool ToolValidator::executeTestQuery(const std::string &tool_name, const std::string &query)
        {
            if (!tool_call_func_)
            {
                return true;
            }
            try
            {
                auto res = tool_call_func_(tool_name, query);
                return res.success ||
                       res.error.find("param") != std::string::npos ||
                       res.error.find("argument") != std::string::npos;
            }
            catch (...)
            {
                return false;
            }
        }

    } // namespace rag
} // namespace mcp
