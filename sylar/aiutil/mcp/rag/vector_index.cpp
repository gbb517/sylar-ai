#include "vector_index.h"
#include "sylar/log.h"
#include <jsoncpp/json/json.h>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <chrono>


    namespace mcp
    {
        namespace rag
        {

            namespace
            {
                static Logger::ptr g_logger = SYLAR_LOG_NAME("system");
            }

            void VectorIndex::addTool(const IndexedTool &tool)
            {
                std::lock_guard<std::mutex> lock(mutex_);
                IndexedTool t = tool;
                auto now = std::chrono::system_clock::now().time_since_epoch();
                t.created_at = std::chrono::duration_cast<std::chrono::seconds>(now).count();
                t.updated_at = t.created_at;
                tools_[t.name] = t;
            }

            bool VectorIndex::removeTool(const std::string &tool_name)
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return tools_.erase(tool_name) > 0;
            }

            bool VectorIndex::updateTool(const IndexedTool &tool)
            {
                std::lock_guard<std::mutex> lock(mutex_);
                auto it = tools_.find(tool.name);
                if (it == tools_.end())
                {
                    return false;
                }
                IndexedTool updated = tool;
                updated.created_at = it->second.created_at;
                auto now = std::chrono::system_clock::now().time_since_epoch();
                updated.updated_at = std::chrono::duration_cast<std::chrono::seconds>(now).count();
                it->second = updated;
                return true;
            }

            const IndexedTool *VectorIndex::getTool(const std::string &tool_name) const
            {
                std::lock_guard<std::mutex> lock(mutex_);
                auto it = tools_.find(tool_name);
                if (it == tools_.end())
                {
                    return nullptr;
                }
                return &it->second;
            }

            bool VectorIndex::hasTool(const std::string &tool_name) const
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return tools_.find(tool_name) != tools_.end();
            }

            std::vector<IndexedTool> VectorIndex::getAllTools() const
            {
                std::lock_guard<std::mutex> lock(mutex_);
                std::vector<IndexedTool> out;
                out.reserve(tools_.size());
                for (const auto &kv : tools_)
                {
                    out.push_back(kv.second);
                }
                return out;
            }

            std::vector<SearchResult> VectorIndex::search(const std::vector<float> &query_embedding,
                                                          int top_k,
                                                          float threshold) const
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (tools_.empty() || query_embedding.empty())
                {
                    return {};
                }

                std::vector<SearchResult> all;
                all.reserve(tools_.size());
                for (const auto &kv : tools_)
                {
                    const auto &t = kv.second;
                    if (t.embedding.empty())
                    {
                        continue;
                    }
                    float sim = cosineSimilarity(query_embedding, t.embedding);
                    all.push_back({t, sim});
                }

                std::sort(all.begin(), all.end(), [](const SearchResult &a, const SearchResult &b)
                          { return a.similarity > b.similarity; });

                std::vector<SearchResult> filtered;
                for (const auto &r : all)
                {
                    if (r.similarity >= threshold)
                    {
                        filtered.push_back(r);
                    }
                }

                if (filtered.empty() && !all.empty())
                {
                    filtered.push_back(all.front());
                }
                if (static_cast<int>(filtered.size()) > top_k)
                {
                    filtered.resize(top_k);
                }
                return filtered;
            }

            float VectorIndex::cosineSimilarity(const std::vector<float> &a, const std::vector<float> &b)
            {
                if (a.size() != b.size() || a.empty())
                {
                    return 0.0f;
                }
                float dot = 0.0f;
                float na = 0.0f;
                float nb = 0.0f;
                for (size_t i = 0; i < a.size(); ++i)
                {
                    dot += a[i] * b[i];
                    na += a[i] * a[i];
                    nb += b[i] * b[i];
                }
                if (na == 0.0f || nb == 0.0f)
                {
                    return 0.0f;
                }
                return dot / (std::sqrt(na) * std::sqrt(nb));
            }

            bool VectorIndex::saveToFile(const std::string &path) const
            {
                std::lock_guard<std::mutex> lock(mutex_);
                try
                {
                    Json::Value tools_json(Json::arrayValue);
                    for (const auto &kv : tools_)
                    {
                        const auto &t = kv.second;
                        Json::Value item(Json::objectValue);
                        item["name"] = t.name;
                        item["description"] = t.description;
                        item["input_schema"] = t.input_schema;
                        item["created_at"] = static_cast<Json::Int64>(t.created_at);
                        item["updated_at"] = static_cast<Json::Int64>(t.updated_at);
                        Json::Value emb(Json::arrayValue);
                        for (float v : t.embedding)
                        {
                            emb.append(v);
                        }
                        item["embedding"] = emb;
                        tools_json.append(item);
                    }

                    Json::Value root(Json::objectValue);
                    root["version"] = version_;
                    root["model"] = "text-embedding-v2";
                    int dim = 1536;
                    if (!tools_.empty() && !tools_.begin()->second.embedding.empty())
                    {
                        dim = static_cast<int>(tools_.begin()->second.embedding.size());
                    }
                    root["dimension"] = dim;
                    root["tools"] = tools_json;

                    std::ofstream ofs(path);
                    if (!ofs.is_open())
                    {
                        SYLAR_LOG_ERROR(g_logger) << "open index file failed: " << path;
                        return false;
                    }
                    ofs << root.toStyledString();
                    return true;
                }
                catch (const std::exception &e)
                {
                    SYLAR_LOG_ERROR(g_logger) << "save index error: " << e.what();
                    return false;
                }
            }

            bool VectorIndex::loadFromFile(const std::string &path)
            {
                std::lock_guard<std::mutex> lock(mutex_);
                try
                {
                    std::ifstream ifs(path);
                    if (!ifs.is_open())
                    {
                        SYLAR_LOG_WARN(g_logger) << "index file not found: " << path;
                        return false;
                    }
                    Json::Value root;
                    Json::CharReaderBuilder builder;
                    std::string errs;
                    if (!Json::parseFromStream(builder, ifs, &root, &errs))
                    {
                        SYLAR_LOG_ERROR(g_logger) << "parse index error: " << errs;
                        return false;
                    }
                    tools_.clear();
                    if (root.isMember("version"))
                    {
                        version_ = root["version"].asString();
                    }
                    if (root.isMember("tools"))
                    {
                        for (const auto &item : root["tools"])
                        {
                            IndexedTool t;
                            t.name = item.get("name", "").asString();
                            t.description = item.get("description", "").asString();
                            t.input_schema = item.get("input_schema", "").asString();
                            t.created_at = item.get("created_at", 0).asInt64();
                            t.updated_at = item.get("updated_at", 0).asInt64();
                            if (item.isMember("embedding"))
                            {
                                for (const auto &v : item["embedding"])
                                {
                                    t.embedding.push_back(v.asFloat());
                                }
                            }
                            if (!t.name.empty())
                            {
                                tools_[t.name] = t;
                            }
                        }
                    }
                    SYLAR_LOG_INFO(g_logger) << "loaded vector index: " << tools_.size() << " tools";
                    return true;
                }
                catch (const std::exception &e)
                {
                    SYLAR_LOG_ERROR(g_logger) << "load index error: " << e.what();
                    return false;
                }
            }

            size_t VectorIndex::size() const
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return tools_.size();
            }

            void VectorIndex::clear()
            {
                std::lock_guard<std::mutex> lock(mutex_);
                tools_.clear();
            }

        } // namespace rag
    } // namespace mcp

