/**
 * AI MCP tool 解析json内容并合并提示词
 */
#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include <regex>
#include <fstream>
#include <sstream>
#include <iostream>
#include "sylar/util/json_util.h"

// MCP工具定义
struct AITool
{
    std::string name;
    std::unordered_map<std::string, std::string> params;
    std::string desc;
};

// 转换为工具调用
struct AIToolCall
{
    std::string toolName;
    Json::Value args;
    bool isToolCall = false;
};

class AIConfig
{
public:
    // 从指定路径的文件中加载AI配置
    bool loadFromFile(const std::string &path);

    // 根据用户输入和内部存储的提示模板以及工具列表，构建一个完整的提示字符串，发送给AI模型
    std::string buildPrompt(const std::string &userInput) const;

    // 使用外部提供的工具列表文本构建提示（保留模板中其它占位符行为）
    std::string buildPromptWithToolList(const std::string &userInput, const std::string &toolListText) const;

    // 解析AI模型的响应所对应工具
    AIToolCall parseAIResponse(const std::string &response) const;

    // 执行工具后产生的后续提示词
    std::string buildToolResultPrompt(const std::string &userInput, const std::string &toolname,
                                      const Json::Value &toolargs, const Json::Value &toolresult) const;

private:
    /// 构建AI提示的模板字符串
    std::string promptTemplate_;
    /// 可用的AI工具列表
    std::vector<AITool> tools_;

    // 根据 tools_ 成员变量构建一个描述所有可用工具的字符串
    std::string buildToolList() const;
};