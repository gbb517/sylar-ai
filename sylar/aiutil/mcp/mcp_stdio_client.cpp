#include "mcp_stdio_client.h"

#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <poll.h>
#include <fcntl.h>
#include <errno.h>

#include <sstream>
#include <vector>

#include "sylar/util/json_util.h"
#include "sylar/log.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

namespace
{
    Json::Value MakeRequest(const std::string &method, const Json::Value &params = Json::Value())
    {
        static int64_t rid = 1;
        Json::Value req(Json::objectValue);
        req["jsonrpc"] = "2.0";
        req["id"] = static_cast<Json::Int64>(rid++);
        req["method"] = method;
        if (!params.isNull())
            req["params"] = params;
        return req;
    }
}

MCPStdioClient::MCPStdioClient() {}

MCPStdioClient::~MCPStdioClient() { stop(); }

bool MCPStdioClient::start(const std::string &cmd)
{
    if (running_)
        return true;

    int in_pipe[2];  // parent write -> child read
    int out_pipe[2]; // child write -> parent read
    if (pipe(in_pipe) != 0)
    {
        return false;
    }
    if (pipe(out_pipe) != 0)
    {
        close(in_pipe[0]);
        close(in_pipe[1]);
        return false;
    }

    pid_t pid = fork();
    if (pid < 0)
    {
        close(in_pipe[0]);
        close(in_pipe[1]);
        close(out_pipe[0]);
        close(out_pipe[1]);
        return false;
    }

    if (pid == 0)
    {
        // child
        dup2(in_pipe[0], STDIN_FILENO);
        dup2(out_pipe[1], STDOUT_FILENO);
        close(in_pipe[0]);
        close(in_pipe[1]);
        close(out_pipe[0]);
        close(out_pipe[1]);
        execl("/bin/sh", "sh", "-c", cmd.c_str(), (char *)nullptr);
        _exit(127);
    }

    // parent
    child_pid_ = pid;
    stdin_fd_ = in_pipe[1];
    stdout_fd_ = out_pipe[0];
    close(in_pipe[0]);
    close(out_pipe[1]);

    // set non-blocking for stdout
    fcntl(stdout_fd_, F_SETFL, O_NONBLOCK);

    // send initialize
    Json::Value init_req = MakeRequest("initialize", Json::objectValue);
    try
    {
        Json::Value resp = sendRequest(init_req, 3000);
        (void)resp;
        running_ = true;
        return true;
    }
    catch (const std::exception &e)
    {
        SYLAR_LOG_ERROR(g_logger) << "initialize failed: " << e.what();
        stop();
        return false;
    }
}

void MCPStdioClient::stop()
{
    if (!running_ && child_pid_ == -1)
        return;
    if (stdin_fd_ != -1)
        close(stdin_fd_);
    if (stdout_fd_ != -1)
        close(stdout_fd_);
    stdin_fd_ = stdout_fd_ = -1;

    if (child_pid_ > 0)
    {
        int status = 0;
        waitpid(child_pid_, &status, 0);
        child_pid_ = -1;
    }
    running_ = false;
}

Json::Value MCPStdioClient::listTools(int ttl_ms)
{
    auto now = std::chrono::steady_clock::now();
    if (!cached_tools_.isNull())
    {
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - cached_at_).count();
        if (elapsed < ttl_ms)
        {
            return cached_tools_;
        }
    }
    Json::Value req = MakeRequest("tools/list", Json::objectValue);
    Json::Value resp = sendRequest(req, 3000);
    cached_tools_ = resp;
    cached_at_ = now;
    return resp;
}

Json::Value MCPStdioClient::callTool(const std::string &name, const Json::Value &args, int timeout_ms)
{
    Json::Value params(Json::objectValue);
    params["name"] = name;
    params["arguments"] = args;
    Json::Value req = MakeRequest("tools/call", params);
    return sendRequest(req, timeout_ms);
}

Json::Value MCPStdioClient::sendRequest(const Json::Value &req, int timeout_ms)
{
    if (stdin_fd_ == -1 || stdout_fd_ == -1)
    {
        throw std::runtime_error("stdio not initialized");
    }
    std::string body = JsonUtil::ToString(req) + "\n";
    ssize_t w = write(stdin_fd_, body.data(), body.size());
    if (w != (ssize_t)body.size())
    {
        throw std::runtime_error("write request failed");
    }

    auto line = readLine(timeout_ms);
    if (!line.has_value())
    {
        throw std::runtime_error("read response timeout");
    }
    Json::Value resp;
    if (!JsonUtil::FromString(resp, *line))
    {
        throw std::runtime_error("invalid json response");
    }
    if (resp.isMember("error"))
    {
        std::string msg = resp["error"].isMember("message") ? resp["error"]["message"].asString() : "error";
        throw std::runtime_error(msg);
    }
    return resp.isMember("result") ? resp["result"] : Json::Value(Json::objectValue);
}

std::optional<std::string> MCPStdioClient::readLine(int timeout_ms)
{
    std::string buf;
    char tmp[512];

    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    while (true)
    {
        struct pollfd pfd;
        pfd.fd = stdout_fd_;
        pfd.events = POLLIN;
        int wait_ms = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        if (wait_ms < 0)
            wait_ms = 0;
        int r = poll(&pfd, 1, wait_ms);
        if (r == 0)
        {
            return std::nullopt; // timeout
        }
        if (r < 0)
        {
            if (errno == EINTR)
                continue;
            return std::nullopt;
        }
        if (pfd.revents & POLLIN)
        {
            ssize_t n = read(stdout_fd_, tmp, sizeof(tmp));
            if (n > 0)
            {
                buf.append(tmp, tmp + n);
                size_t pos;
                while ((pos = buf.find('\n')) != std::string::npos)
                {
                    std::string line = buf.substr(0, pos);
                    buf.erase(0, pos + 1);
                    return line;
                }
            }
            else if (n == 0)
            {
                return std::nullopt; // EOF
            }
        }
        if (std::chrono::steady_clock::now() >= deadline)
        {
            return std::nullopt;
        }
    }
}
