#pragma once

#include <jsoncpp/json/json.h>
#include <string>
#include <optional>
#include <chrono>

// 通过子进程 stdio 与 MCP server 通信的轻量客户端
class MCPStdioClient
{
public:
    MCPStdioClient();
    ~MCPStdioClient();

    // 启动子进程，cmd 为可执行路径（含参数）。成功返回 true
    bool start(const std::string &cmd);

    // 停止子进程并清理管道
    void stop();

    // 拉取工具列表，带缓存 ttl_ms
    Json::Value listTools(int ttl_ms = 60000);

    // 调用工具
    Json::Value callTool(const std::string &name, const Json::Value &args, int timeout_ms = 20000);

    bool running() const { return running_; }

private:
    Json::Value sendRequest(const Json::Value &req, int timeout_ms);
    std::optional<std::string> readLine(int timeout_ms);

private:
    int stdin_fd_{-1};  // 写入子进程 stdin
    int stdout_fd_{-1}; // 读取子进程 stdout
    pid_t child_pid_{-1};
    bool running_{false};

    // 缓存 tools/list 结果
    Json::Value cached_tools_;
    std::chrono::steady_clock::time_point cached_at_{};
};
