#include "tool_retriever.h"
#include "sylar/log.h"

#include <jsoncpp/json/json.h>
#include <sstream>

namespace mcp
{
    namespace rag
    {

        namespace
        {
            static Logger::ptr g_logger = SYLAR_LOG_NAME("system");
        }

        ToolRetriever::ToolRetriever(const RetrieverConfig &config)
            : config_(config)
        {
        }

        ToolRetriever::~ToolRetriever()
        {
            if (initialized_)
            {
                shutdown();
            }
        }

        bool ToolRetriever::initialize()
        {
            if (initialized_)
            {
                SYLAR_LOG_WARN(g_logger) << "ToolRetriever already initialized";
                return true;
            }
            try
            {
                embedding_service_ = std::make_unique<EmbeddingService>(config_.embedding_config);
                cache_ = std::make_unique<EmbeddingCache>(config_.cache_config);
                index_ = std::make_unique<VectorIndex>();
                if (!config_.index_path.empty())
                {
                    index_->loadFromFile(config_.index_path);
                }
                initialized_ = true;
                SYLAR_LOG_INFO(g_logger) << "ToolRetriever initialized";
                return true;
            }
            catch (const std::exception &e)
            {
                SYLAR_LOG_ERROR(g_logger) << "ToolRetriever init failed: " << e.what();
                return false;
            }
        }

        void ToolRetriever::shutdown()
        {
            if (!initialized_)
            {
                return;
            }
            if (config_.auto_save_index && !config_.index_path.empty())
            {
                saveIndex();
            }
            embedding_service_.reset();
            cache_.reset();
            index_.reset();
            initialized_ = false;
        }

        void ToolRetriever::indexTools(const std::vector<ToolInfo> &tools)
        {
            if (!initialized_)
            {
                SYLAR_LOG_ERROR(g_logger) << "ToolRetriever not initialized";
                return;
            }
            for (const auto &t : tools)
            {
                addTool(t);
            }
        }

        void ToolRetriever::indexSchemas(const std::vector<MCPToolSchema> &schemas)
        {
            std::vector<ToolInfo> list;
            list.reserve(schemas.size());
            for (const auto &s : schemas)
            {
                list.push_back(FromSchema(s));
            }
            indexTools(list);
        }

        void ToolRetriever::addTool(const ToolInfo &tool)
        {
            if (!initialized_)
            {
                SYLAR_LOG_ERROR(g_logger) << "ToolRetriever not initialized";
                return;
            }
            try
            {
                std::string tool_text = buildToolText(tool);
                std::vector<float> emb = getEmbedding(tool_text);

                IndexedTool indexed;
                indexed.name = tool.name;
                indexed.description = tool.description;
                indexed.input_schema = tool.input_schema;
                indexed.embedding = emb;
                index_->addTool(indexed);
                SYLAR_LOG_INFO(g_logger) << "Indexed tool: " << tool.name;
            }
            catch (const std::exception &e)
            {
                SYLAR_LOG_ERROR(g_logger) << "Add tool failed: " << tool.name << " - " << e.what();
            }
        }

        bool ToolRetriever::removeTool(const std::string &tool_name)
        {
            if (!initialized_)
            {
                return false;
            }
            return index_->removeTool(tool_name);
        }

        void ToolRetriever::refreshIndex()
        {
            if (!initialized_)
            {
                return;
            }
            auto tools = index_->getAllTools();
            index_->clear();
            for (const auto &t : tools)
            {
                ToolInfo info{t.name, t.description, t.input_schema};
                addTool(info);
            }
        }

        bool ToolRetriever::saveIndex()
        {
            if (!initialized_ || config_.index_path.empty())
            {
                return false;
            }
            return index_->saveToFile(config_.index_path);
        }

        bool ToolRetriever::loadIndex()
        {
            if (!initialized_ || config_.index_path.empty())
            {
                return false;
            }
            return index_->loadFromFile(config_.index_path);
        }

        std::vector<RetrievedTool> ToolRetriever::retrieve(const std::string &query)
        {
            return retrieve(query, config_.top_k);
        }

        std::vector<RetrievedTool> ToolRetriever::retrieve(const std::string &query, int top_k)
        {
            if (!initialized_)
            {
                SYLAR_LOG_ERROR(g_logger) << "ToolRetriever not initialized";
                return {};
            }
            if (index_->size() == 0)
            {
                SYLAR_LOG_WARN(g_logger) << "Index is empty";
                return {};
            }
            try
            {
                std::vector<float> q = getEmbedding(query);
                auto results = index_->search(q, top_k, config_.similarity_threshold);
                std::vector<RetrievedTool> out;
                out.reserve(results.size());
                for (const auto &r : results)
                {
                    RetrievedTool t;
                    t.name = r.tool.name;
                    t.description = r.tool.description;
                    t.input_schema = r.tool.input_schema;
                    t.relevance_score = r.similarity;
                    out.push_back(t);
                }
                return out;
            }
            catch (const std::exception &e)
            {
                SYLAR_LOG_ERROR(g_logger) << "Retrieve failed: " << e.what();
                return {};
            }
        }

        std::vector<RetrievedTool> ToolRetriever::getAllTools() const
        {
            if (!initialized_)
            {
                return {};
            }
            auto tools = index_->getAllTools();
            std::vector<RetrievedTool> out;
            out.reserve(tools.size());
            for (const auto &t : tools)
            {
                RetrievedTool rt;
                rt.name = t.name;
                rt.description = t.description;
                rt.input_schema = t.input_schema;
                rt.relevance_score = 1.0f;
                out.push_back(rt);
            }
            return out;
        }

        std::string ToolRetriever::toFunctionCallingFormat(const std::vector<RetrievedTool> &tools)
        {
            Json::Value arr(Json::arrayValue);
            for (const auto &t : tools)
            {
                Json::Value f(Json::objectValue);
                f["name"] = t.name;
                f["description"] = t.description;
                if (!t.input_schema.empty())
                {
                    Json::Value schema;
                    if (JsonUtil::FromString(schema, t.input_schema))
                    {
                        f["parameters"] = schema;
                    }
                }
                arr.append(f);
            }
            Json::StreamWriterBuilder builder;
            builder["indentation"] = "  ";
            return Json::writeString(builder, arr);
        }

        size_t ToolRetriever::getIndexSize() const
        {
            if (!initialized_)
            {
                return 0;
            }
            return index_->size();
        }

        CacheStats ToolRetriever::getCacheStats() const
        {
            if (!initialized_ || !cache_)
            {
                return CacheStats{};
            }
            return cache_->getStats();
        }

        std::vector<float> ToolRetriever::getEmbedding(const std::string &text)
        {
            if (cache_)
            {
                auto cached = cache_->get(text);
                if (cached.has_value())
                {
                    return cached.value();
                }
            }
            std::vector<float> emb = embedding_service_->embed(text);
            if (cache_)
            {
                cache_->put(text, emb);
            }
            return emb;
        }

        std::string ToolRetriever::buildToolText(const ToolInfo &tool)
        {
            std::ostringstream oss;
            oss << "Tool: " << tool.name << "\n";
            oss << "Description: " << tool.description << "\n";
            if (!tool.input_schema.empty())
            {
                Json::Value schema;
                if (JsonUtil::FromString(schema, tool.input_schema) && schema.isMember("properties"))
                {
                    oss << "Parameters: ";
                    const auto &props = schema["properties"];
                    Json::Value::Members keys = props.getMemberNames();
                    for (size_t i = 0; i < keys.size(); ++i)
                    {
                        const std::string &k = keys[i];
                        oss << k;
                        if (props[k].isMember("description"))
                        {
                            oss << " (" << props[k]["description"].asString() << ")";
                        }
                        if (i + 1 < keys.size())
                        {
                            oss << ", ";
                        }
                    }
                }
            }
            return oss.str();
        }

        ToolInfo ToolRetriever::FromSchema(const MCPToolSchema &schema)
        {
            ToolInfo t;
            t.name = schema.name;
            t.description = schema.description;
            Json::Value obj = ToJsonSchema(schema);
            t.input_schema = JsonUtil::ToString(obj);
            return t;
        }

    } // namespace rag
} // namespace mcp
