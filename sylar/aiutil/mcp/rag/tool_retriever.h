#pragma once

#include "embedding_service.h"
#include "embedding_cache.h"
#include "vector_index.h"
#include "sylar/aiutil/mcp/mcp_schema.h"
#include "sylar/util/json_util.h"

#include <string>
#include <vector>
#include <memory>

namespace mcp
{
    namespace rag
    {

        struct ToolInfo
        {
            std::string name;
            std::string description;
            std::string input_schema;
        };

        struct RetrievedTool
        {
            std::string name;
            std::string description;
            std::string input_schema;
            float relevance_score = 0.0f;
        };

        struct RetrieverConfig
        {
            EmbeddingConfig embedding_config;
            CacheConfig cache_config;
            int top_k = 5;
            float similarity_threshold = 0.3f;
            bool enable_validation = false;
            int validation_timeout_ms = 5000;
            std::string index_path;
            bool auto_save_index = true;
        };

        class ToolRetriever
        {
        public:
            explicit ToolRetriever(const RetrieverConfig &config);
            ~ToolRetriever();

            ToolRetriever(const ToolRetriever &) = delete;
            ToolRetriever &operator=(const ToolRetriever &) = delete;

            bool initialize();
            void shutdown();
            bool isInitialized() const { return initialized_; }

            void indexTools(const std::vector<ToolInfo> &tools);
            void indexSchemas(const std::vector<MCPToolSchema> &schemas);
            void addTool(const ToolInfo &tool);
            bool removeTool(const std::string &tool_name);
            void refreshIndex();
            bool saveIndex();
            bool loadIndex();

            std::vector<RetrievedTool> retrieve(const std::string &query);
            std::vector<RetrievedTool> retrieve(const std::string &query, int top_k);
            std::vector<RetrievedTool> getAllTools() const;

            static std::string toFunctionCallingFormat(const std::vector<RetrievedTool> &tools);

            size_t getIndexSize() const;
            CacheStats getCacheStats() const;
            const RetrieverConfig &getConfig() const { return config_; }

        private:
            std::vector<float> getEmbedding(const std::string &text);
            static std::string buildToolText(const ToolInfo &tool);
            static ToolInfo FromSchema(const MCPToolSchema &schema);

            RetrieverConfig config_;
            std::unique_ptr<EmbeddingService> embedding_service_;
            std::unique_ptr<EmbeddingCache> cache_;
            std::unique_ptr<VectorIndex> index_;
            bool initialized_ = false;
        };

        struct RAGMCPConfig
        {
            bool enabled = false;
            RetrieverConfig retriever_config;
        };

    } // namespace rag
} // namespace mcp
