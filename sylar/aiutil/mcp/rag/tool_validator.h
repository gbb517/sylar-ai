#pragma once

#include "tool_retriever.h"
#include <functional>
#include <string>
#include <vector>


    namespace mcp
    {
        namespace rag
        {

            struct ToolCallResult
            {
                bool success = false;
                std::string error;
            };

            struct ValidationResult
            {
                std::string tool_name;
                bool is_valid = false;
                std::string error_message;
                int64_t duration_ms = 0;
            };

            struct ValidatorConfig
            {
                int timeout_ms = 5000;
                bool treat_timeout_as_valid = true;
                int max_test_queries = 3;
            };

            class ToolValidator
            {
            public:
                using ToolCallFunc = std::function<ToolCallResult(const std::string &tool_name,
                                                                  const std::string &arguments)>;

                explicit ToolValidator(const ValidatorConfig &config);
                ~ToolValidator() = default;

                void setToolCallFunc(ToolCallFunc func) { tool_call_func_ = std::move(func); }

                ValidationResult validate(const RetrievedTool &tool);
                std::vector<ValidationResult> validateBatch(const std::vector<RetrievedTool> &tools);
                std::vector<RetrievedTool> filterInvalid(const std::vector<RetrievedTool> &tools);

                const ValidatorConfig &getConfig() const { return config_; }

            private:
                std::vector<std::string> generateTestQueries(const RetrievedTool &tool);
                bool executeTestQuery(const std::string &tool_name, const std::string &query);

                ValidatorConfig config_;
                ToolCallFunc tool_call_func_;
            };

        } // namespace rag
    } // namespace mcp

