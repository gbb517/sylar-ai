/**
 * 注册 MCP Tool 工具
 */
#pragma once
#include <string>
#include <unordered_map>
#include <functional>
#include <stdexcept>
#include <iostream>
#include <ctime>
// #include <curl/curl.h>
#include "sylar/util/json_util.h"

class AIToolRegistry{
public:
    typedef std::function<Json::Value(const Json::Value&)> ToolFunc;

    /**
     * @brief 构造函数，自动注册内置工具
     */
    AIToolRegistry();

    // 将一个工具函数注册到注册表, 工具名称--函数
    void registerTool(const std::string& name, ToolFunc func);

    // 根据名称调用已注册的工具函数
    Json::Value invoke(const std::string& name, const Json::Value& args) const;

    bool hasTool(const std::string& name) const;

private:
    /// 工具名称到函数的映射
    std::unordered_map<std::string, ToolFunc> tools_;

    // 工具函数
    static Json::Value getWeather(const Json::Value& args);
    static Json::Value getTime(const Json::Value& args);
};