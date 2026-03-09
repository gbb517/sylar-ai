#include "embedding_service.h"
#include "sylar/log.h"
#include "sylar/util/json_util.h"

#include <curl/curl.h>
#include <jsoncpp/json/json.h>
#include <cstdlib>
#include <cmath>
#include <thread>
#include <random>
#include <stdexcept>

namespace mcp
{
    namespace rag
    {

        namespace
        {
            static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

            size_t WriteCallback(void *contents, size_t size, size_t nmemb, void *userp)
            {
                auto *buffer = static_cast<std::string *>(userp);
                buffer->append(static_cast<char *>(contents), size * nmemb);
                return size * nmemb;
            }
        }

        bool EmbeddingConfig::loadApiKeyFromEnv()
        {
            const char *key = std::getenv("DASHSCOPE_API_KEY");
            if (key && key[0] != '\0')
            {
                api_key = key;
                return true;
            }
            return false;
        }

        bool EmbeddingConfig::validate() const
        {
            if (api_key.empty())
            {
                return false;
            }
            if (model.empty() || dimension <= 0)
            {
                return false;
            }
            if (max_retries < 0 || timeout_ms <= 0 || initial_retry_delay_ms <= 0)
            {
                return false;
            }
            return true;
        }

        EmbeddingService::EmbeddingService(const EmbeddingConfig &config)
            : config_(config)
        {
            if (config_.api_key.empty())
            {
                config_.loadApiKeyFromEnv();
            }
            curl_global_init(CURL_GLOBAL_DEFAULT);
        }

        EmbeddingService::~EmbeddingService()
        {
            curl_global_cleanup();
        }

        std::vector<float> EmbeddingService::embed(const std::string &text)
        {
            auto results = embedBatch({text});
            if (results.empty())
            {
                throw std::runtime_error("Empty embedding result");
            }
            return results[0];
        }

        std::vector<std::vector<float>> EmbeddingService::embedBatch(const std::vector<std::string> &texts)
        {
            if (texts.empty())
            {
                return {};
            }
            if (!config_.validate())
            {
                throw std::runtime_error("Invalid EmbeddingConfig: missing api_key or model");
            }

            Json::Value contents(Json::arrayValue);
            for (const auto &t : texts)
            {
                Json::Value item(Json::objectValue);
                item["text"] = t.empty() ? " " : t;
                contents.append(item);
            }

            Json::Value body(Json::objectValue);
            body["model"] = config_.model;
            Json::Value input(Json::objectValue);
            input["contents"] = contents;
            body["input"] = input;

            std::string request_body = JsonUtil::ToString(body);
            std::string response = callApiWithRetry(request_body);
            return parseEmbeddingResponse(response);
        }

        float EmbeddingService::cosineSimilarity(const std::vector<float> &a, const std::vector<float> &b)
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

        std::string EmbeddingService::sendPostRequest(const std::string &data)
        {
            CURL *curl = curl_easy_init();
            if (!curl)
            {
                throw std::runtime_error("Failed to init curl");
            }

            std::string response;
            struct curl_slist *headers = nullptr;
            headers = curl_slist_append(headers, "Content-Type: application/json");
            std::string auth = "Authorization: Bearer " + config_.api_key;
            headers = curl_slist_append(headers, auth.c_str());

            curl_easy_setopt(curl, CURLOPT_URL, config_.api_url.c_str());
            curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, data.c_str());
            curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
            curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
            curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, config_.timeout_ms);

            CURLcode res = curl_easy_perform(curl);
            curl_slist_free_all(headers);
            curl_easy_cleanup(curl);

            if (res != CURLE_OK)
            {
                throw std::runtime_error(std::string("CURL error: ") + curl_easy_strerror(res));
            }
            return response;
        }

        std::string EmbeddingService::callApiWithRetry(const std::string &request_body)
        {
            last_retry_stats_ = RetryStats{};
            std::exception_ptr last_exception;

            for (int attempt = 0; attempt <= config_.max_retries; ++attempt)
            {
                last_retry_stats_.total_attempts++;
                if (attempt > 0)
                {
                    int delay = calculateBackoffDelay(attempt);
                    last_retry_stats_.retry_delays_ms.push_back(delay);
                    if (retry_callback_)
                    {
                        retry_callback_(attempt, delay);
                    }
                    SYLAR_LOG_WARN(g_logger) << "Embedding retry " << attempt << "/" << config_.max_retries
                                             << ", delay=" << delay << "ms";
                    std::this_thread::sleep_for(std::chrono::milliseconds(delay));
                }

                try
                {
                    std::string resp = sendPostRequest(request_body);
                    last_retry_stats_.successful_attempts++;
                    return resp;
                }
                catch (const std::exception &e)
                {
                    last_retry_stats_.failed_attempts++;
                    last_exception = std::current_exception();
                    SYLAR_LOG_ERROR(g_logger) << "Embedding call failed: " << e.what();
                }
            }

            if (last_exception)
            {
                std::rethrow_exception(last_exception);
            }
            throw std::runtime_error("Embedding API failed after retries");
        }

        int EmbeddingService::calculateBackoffDelay(int attempt) const
        {
            int base = config_.initial_retry_delay_ms * (1 << (attempt - 1));
            std::uniform_int_distribution<int> dist(0, base / 4 + 1);
            static thread_local std::mt19937 rng{std::random_device{}()};
            return base + dist(rng);
        }

        std::vector<std::vector<float>> EmbeddingService::parseEmbeddingResponse(const std::string &response)
        {
            Json::Value root;
            if (!JsonUtil::FromString(root, response))
            {
                throw std::runtime_error("Embedding response parse error");
            }

            if (root.isMember("code"))
            {
                std::string msg = root.isMember("message") ? root["message"].asString() : "DashScope error";
                throw std::runtime_error(msg);
            }

            std::vector<std::vector<float>> results;
            const Json::Value &output = root["output"];
            if (output.isObject() && output.isMember("embeddings"))
            {
                for (const auto &item : output["embeddings"])
                {
                    std::vector<float> emb;
                    if (item.isMember("embedding"))
                    {
                        for (const auto &v : item["embedding"])
                        {
                            emb.push_back(v.asFloat());
                        }
                    }
                    if (!emb.empty())
                    {
                        results.push_back(std::move(emb));
                    }
                }
            }

            if (results.empty())
            {
                throw std::runtime_error("No embeddings in response");
            }
            return results;
        }

    } // namespace rag
} // namespace mcp
