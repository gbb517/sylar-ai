#pragma once

#include <string>
#include <vector>
#include <memory>
#include <functional>

namespace mcp
{
    namespace rag
    {

        struct EmbeddingConfig
        {
            std::string api_key = "sk-0459b6701a44426c819847d09750c0f9";
            std::string model = "qwen3-vl-embedding"; // qwen3-vl-embedding
            int dimension = 1536;
            int max_retries = 3;
            int timeout_ms = 10000;
            int initial_retry_delay_ms = 1000;
            std::string api_url = "https://dashscope.aliyuncs.com/api/v1/services/embeddings/multimodal-embedding/multimodal-embedding";

            bool loadApiKeyFromEnv();
            bool validate() const;
        };

        struct RetryStats
        {
            int total_attempts = 0;
            int successful_attempts = 0;
            int failed_attempts = 0;
            std::vector<int> retry_delays_ms;
        };

        class EmbeddingService
        {
        public:
            explicit EmbeddingService(const EmbeddingConfig &config);
            ~EmbeddingService();

            EmbeddingService(const EmbeddingService &) = delete;
            EmbeddingService &operator=(const EmbeddingService &) = delete;

            std::vector<float> embed(const std::string &text);
            std::vector<std::vector<float>> embedBatch(const std::vector<std::string> &texts);

            static float cosineSimilarity(const std::vector<float> &a, const std::vector<float> &b);

            const EmbeddingConfig &getConfig() const { return config_; }
            const RetryStats &getLastRetryStats() const { return last_retry_stats_; }

            using RetryCallback = std::function<void(int attempt, int delay_ms)>;
            void setRetryCallback(RetryCallback cb) { retry_callback_ = std::move(cb); }

        private:
            std::string sendPostRequest(const std::string &data);
            std::string callApiWithRetry(const std::string &request_body);
            int calculateBackoffDelay(int attempt) const;
            std::vector<std::vector<float>> parseEmbeddingResponse(const std::string &response);

            EmbeddingConfig config_;
            RetryStats last_retry_stats_;
            RetryCallback retry_callback_;
        };

    } // namespace rag
} // namespace mcp
