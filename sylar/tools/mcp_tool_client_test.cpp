#include "sylar/aiutil/mcp/mcp_stdio_client.h"
#include "sylar/log.h"
#include "sylar/util/json_util.h"

#include <iostream>
#include <string>

int main(int argc, char *argv[])
{
    std::string cmd = "bin/mcp_tool_server";
    if (argc > 1)
    {
        cmd = argv[1];
    }

    MCPStdioClient client;
    if (!client.start(cmd))
    {
        std::cerr << "Failed to start MCP server: " << cmd << std::endl;
        return 1;
    }

    try
    {
        auto tools = client.listTools();
        std::cout << "tools/list =>\n"
                  << JsonUtil::ToString(tools) << std::endl;

        auto t1 = client.callTool("get_time", Json::Value(Json::objectValue));
        std::cout << "tools/call get_time =>\n"
                  << JsonUtil::ToString(t1) << std::endl;

        Json::Value args(Json::objectValue);
        args["city"] = "Beijing";
        auto t2 = client.callTool("get_weather", args);
        std::cout << "tools/call get_weather =>\n"
                  << JsonUtil::ToString(t2) << std::endl;
    }
    catch (const std::exception &e)
    {
        std::cerr << "MCP test error: " << e.what() << std::endl;
        client.stop();
        return 2;
    }

    client.stop();
    return 0;
}
