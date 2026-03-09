#pragma once

#include <string>
#include <vector>
#include <optional>
#include <unordered_map>
#include <list>
#include <mutex>
#include <chrono>


    namespace mcp
    {
        namespace rag
        {

            struct CacheConfig
            {
                size_t max_size = 1000;
                int ttl_seconds = 3600;
                bool enabled = true;
            };

            struct CacheStats
            {
                size_t hits = 0;
                size_t misses = 0;
                size_t evictions = 0;
                size_t size = 0;

                float hitRate() const
                {
                    size_t total = hits + misses;
                    return total > 0 ? static_cast<float>(hits) / total : 0.0f;
                }
            };

            class EmbeddingCache
            {
            public:
                explicit EmbeddingCache(const CacheConfig &config);
                ~EmbeddingCache() = default;

                EmbeddingCache(const EmbeddingCache &) = delete;
                EmbeddingCache &operator=(const EmbeddingCache &) = delete;

                std::optional<std::vector<float>> get(const std::string &text);
                void put(const std::string &text, const std::vector<float> &embedding);
                bool contains(const std::string &text) const;
                bool remove(const std::string &text);
                void clear();
                size_t size() const;
                CacheStats getStats() const;
                void resetStats();

                const CacheConfig &getConfig() const { return config_; }
                std::string getLastEvictedKey() const { return last_evicted_key_; }

            private:
                struct CacheEntry
                {
                    std::vector<float> embedding;
                    std::chrono::steady_clock::time_point created_at;
                };

                using CacheList = std::list<std::pair<std::string, CacheEntry>>;
                using CacheMap = std::unordered_map<std::string, CacheList::iterator>;

                bool isExpired(const CacheEntry &entry) const;
                void evictLRU();
                void moveToFront(CacheMap::iterator it);

                CacheConfig config_;
                CacheList cache_list_;
                CacheMap cache_map_;
                mutable std::mutex mutex_;

                mutable CacheStats stats_;
                std::string last_evicted_key_;
            };

        } // namespace rag
    } // namespace mcp

