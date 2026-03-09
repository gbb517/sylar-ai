#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <mutex>
#include <cstdint>


    namespace mcp
    {
        namespace rag
        {

            struct IndexedTool
            {
                std::string name;
                std::string description;
                std::string input_schema;
                std::vector<float> embedding;
                int64_t created_at = 0;
                int64_t updated_at = 0;
            };

            struct SearchResult
            {
                IndexedTool tool;
                float similarity = 0.0f;
            };

            class VectorIndex
            {
            public:
                VectorIndex() = default;
                ~VectorIndex() = default;

                VectorIndex(const VectorIndex &) = delete;
                VectorIndex &operator=(const VectorIndex &) = delete;

                void addTool(const IndexedTool &tool);
                bool removeTool(const std::string &tool_name);
                bool updateTool(const IndexedTool &tool);
                const IndexedTool *getTool(const std::string &tool_name) const;
                bool hasTool(const std::string &tool_name) const;
                std::vector<IndexedTool> getAllTools() const;

                std::vector<SearchResult> search(const std::vector<float> &query_embedding,
                                                 int top_k,
                                                 float threshold = 0.0f) const;

                static float cosineSimilarity(const std::vector<float> &a, const std::vector<float> &b);

                bool saveToFile(const std::string &path) const;
                bool loadFromFile(const std::string &path);

                size_t size() const;
                void clear();

                std::string getVersion() const { return version_; }
                void setVersion(const std::string &v) { version_ = v; }

            private:
                std::unordered_map<std::string, IndexedTool> tools_;
                mutable std::mutex mutex_;
                std::string version_ = "1.0";
            };

        } // namespace rag
    } // namespace mcp

