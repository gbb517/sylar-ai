#include "sylar/aiutil/aiHelper.h"
#include "sylar/config.h"
#include "sylar/env.h"
#include "sylar/log.h"

#include <iostream>
#include <string>

int main(int argc, char *argv[])
{
    // 默认配置
    std::string config_dir = "/root/sylar/sylar/conf"; // 可以通过参数覆盖
    std::string mcp_cmd = "bin/mcp_tool_server";
    std::string question = "帮我查询北京的天气";
    std::string model_type = "4"; // AliyunMcpStrategy

    for (int i = 1; i < argc; ++i)
    {
        std::string arg = argv[i];
        if (arg == "--config-dir" && i + 1 < argc)
        {
            config_dir = argv[++i];
        }
        else if (arg == "--mcp-cmd" && i + 1 < argc)
        {
            mcp_cmd = argv[++i];
        }
        else if (arg == "--question" && i + 1 < argc)
        {
            question = argv[++i];
        }
        else if (arg == "--model" && i + 1 < argc)
        {
            model_type = argv[++i];
        }
    }

    // 设置配置路径，加载配置（包含阿里云 API Key）
    EnvMgr::GetInstance()->init(argc, argv);
    // 将解析得到的 config_dir 写入 Env，确保后续获取路径一致
    EnvMgr::GetInstance()->add("c", config_dir);
    Config::LoadFromConfDir(config_dir);

    // 设置 MCP server 命令（覆盖配置）
    auto g_mcp_cmd = Config::Lookup("mcp.server_cmd", std::string("bin/mcp_tool_server"), "mcp server cmd");
    g_mcp_cmd->setValue(mcp_cmd);

    // 业务测试：走 AIHelper 的 MCP 分支（首轮 -> 工具 -> 二次补全）
    AIHelper helper;
    // std::cout << helper.getStrategy()->getModel() << std::endl;
    // std::cout << helper.getStrategy()->getApiKey() << std::endl;

    int userid = 1;
    std::string username = "tester";
    std::string sessionid = "sess-1";

    try
    {
        std::string answer = helper.chat(userid, username, sessionid, question, model_type);
        std::cout << "Final answer:\n"
                  << answer << std::endl;
    }
    catch (const std::exception &e)
    {
        std::cerr << "LLM MCP test failed: " << e.what() << std::endl;
        return 2;
    }

    return 0;
}
