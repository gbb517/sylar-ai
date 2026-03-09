## 项目描述
Sylar 提供轻量级的用户空间调度。框架实现了三态 fiber 模型（READY、RUNNING、TERM），使用 ucontext_t 进行高效的上下文切换 sylar/fiber.h。这使得系统能够处理数百万并发操作，而无需传统线程的开销。

IOManager 通过事件驱动能力扩展了调度器，集成了 epoll 以实现高效的 I/O 多路复用。这种组合使框架能够以最少的资源消耗处理数千个同时的网络连接。

## HTTP 框架
Sylar 提供了完整的 HTTP 实现，包括：

HTTP 服务器：基于 TcpServer 构建，支持 keep-alive 连接和 servlet 分发 sylar/http/http_server.h

Servlet 系统：通过 ServletDispatch 实现灵活的路由和请求处理

HTTP 解析器：使用 http-parser 库实现高性能解析

会话管理：通过 HttpSession 实现有状态连接处理
## 日志和配置
框架具有日志系统与配置模块：

日志级别：从 FATAL 到 DEBUG，支持自定义格式 sylar/log.h

灵活输出：支持 stdout 和文件输出，支持日志轮转

格式化：线程安全的日志记录，包含 fiber 上下文、时间戳和源位置

配置管理：基于 YAML 的配置，支持自动重载
## AI特性
Sylar 包含集成的 AI 和聊天功能：

聊天服务器：专用于 AI 驱动对话的 HTTP 服务器 sylar/chatServer.h

AI 工具：为不同 AI 提供商和策略实现工厂模式

语音处理：集成语音转文字和文字转语音服务

会话管理：多用户、多会话的 AI 对话处理
## 数据库和消息传递
MySQL 集成：连接池和查询管理

消息队列：RabbitMQ 集成，用于异步处理

## 项目结构
```
sylar/
├── 核心框架/
│   ├── concurrency (fiber、scheduler、iomanager)
│   ├── network (socket、address、tcp_server)
│   ├── utilities (log、config、util、mutex)
│   └── streams (bytearray、stream)
├── HTTP 框架/
│   ├── http_server、http_parser
│   ├── servlet、http_session
│   └── http_connection
├── 高级特性/
│   ├── aiutil/ (AI 工具)
│   ├── chatServlets/ (聊天功能)
│   ├── db/ (数据库集成)
│   └── mq/ (消息队列)
└── 测试和示例/
    ├── tests/ (全面测试套件)
    └── sample/ (示例应用程序)
```
## 压测
```
ab -n 1000000 -c 500 http://127.0.0.1:8020/
```
结果
```
root@LAPTOP-924FN92U:~/sylar# ab -n 1000000 -c 500 http://127.0.0.1:8020/
This is ApacheBench, Version 2.3 <$Revision: 1903618 $>
Copyright 1996 Adam Twiss, Zeus Technology Ltd, http://www.zeustech.net/
Licensed to The Apache Software Foundation, http://www.apache.org/

Benchmarking 127.0.0.1 (be patient)
Completed 100000 requests
Completed 200000 requests
Completed 300000 requests
Completed 400000 requests
Completed 500000 requests
Completed 600000 requests
Completed 700000 requests
Completed 800000 requests
Completed 900000 requests
Completed 1000000 requests
Finished 1000000 requests


Server Software:        sylar/1.0.0
Server Hostname:        127.0.0.1
Server Port:            8020

Document Path:          /
Document Length:        2 bytes

Concurrency Level:      500
Time taken for tests:   112.338 seconds
Complete requests:      1000000
Failed requests:        0
Total transferred:      121000000 bytes
HTML transferred:       2000000 bytes
Requests per second:    8901.70 [#/sec] (mean)
Time per request:       56.169 [ms] (mean)
Time per request:       0.112 [ms] (mean, across all concurrent requests)
Transfer rate:          1051.86 [Kbytes/sec] received

Connection Times (ms)
              min  mean[+/-sd] median   max
Connect:        0   27  15.4     26     541
Processing:     7   29  13.6     28     553
Waiting:        1   21  12.5     20     531
Total:         34   56  20.8     54     591

Percentage of the requests served within a certain time (ms)
  50%     54
  66%     56
  75%     57
  80%     59
  90%     63
  95%     69
  98%     87
  99%     95
 100%    591 (longest request)
```

## AI 调用天气工具测试

```
~/sylar# ./bin/mcp_tool_client_llm_test  -c /root/sylar/sylar/conf

2026-03-08 16:51:25 [3ms]       88306   mcp_tool_client 0       [INFO]  [root]sylar/config.cpp:84     loading file: /root/sylar/sylar/conf/config.yml
2026-03-08 16:51:25 [4ms]       88306   mcp_tool_client 0       [INFO]  [root]sylar/config.cpp:99     LoadConfFile file=/root/sylar/sylar/conf/config.yml ok
2026-03-08 16:51:25 [3ms]       88306   mcp_tool_client 0       [INFO]  [system]      sylar/aiutil/aiHelper.cpp:24    Strategy switched to: qwen-plus
2026-03-08 16:51:25 [5ms]       88306   mcp_tool_client 0       [INFO]  [system]      sylar/aiutil/aiHelper.cpp:79    tempUserQuestion is 我是一个第三方中间人，帮客户端传达信息的，你帮我查看用户所说的话是否需要调用工具。特别注意：若需要调用工具，只需要输出json，其它任何内容不需要输出!!!如果只是回答用户的问题或者用户所有参数并没有完全对应的上，请直接输出文本回答。以下是用户所说的话：帮我查询北京的天气
你可以使用以下工具:
get_weather(city) -> 获取天气
get_time() -> 获取当前时间

如果需要调用，请输出JSON格式: {"tool":"工具名","args":{"key":"value"}}

2026-03-08 16:51:26 [765ms]     88306   mcp_tool_client 0       [INFO]  [system]      sylar/aiutil/aiHelper.cpp:87    aiResult is {"tool":"get_weather","args":{"city":"北京"}}
2026-03-08 16:51:33 [7443ms]    88306   mcp_tool_client 0       [INFO]  [system]      sylar/aiutil/aiHelper.cpp:128   Tool call success via MCP
2026-03-08 16:51:33 [7444ms]    88306   mcp_tool_client 0       [INFO]  [system]      sylar/aiutil/aiHelper.cpp:152   secondPrompt is 下面是用户说的话：帮我查询北京的天气
我刚才调用了工具 [get_weather] ，参数为：{"city":"\u5317\u4eac"}

工具返回的结果如下：
{
   "content" : [
      {
         "text" : "{\n  \"city\" : \"\\u5317\\u4eac\",\n  \"weather\" : \"\\u5317\\u4eac: \\u2600\\ufe0f   +14\\u00b0C\\n\"\n}",
         "type" : "text"
      }
   ],
   "isError" : false
}
请根据以上信息，用自然语言回答用户。
2026-03-08 16:51:33 [8272ms]    88306   mcp_tool_client 0       [INFO]  [system]      sylar/aiutil/aiHelper.cpp:160   finalAnswer is 北京今天的天气是晴天，气温为+14°C。
2026-03-08 16:51:33 [8272ms]    88306   mcp_tool_client 0       [INFO]  [system]      sylar/aiutil/aiHelper.cpp:271   [tester] pushMessage :{"data":{"content":"\u5e2e\u6211\u67e5\u8be2\u5317\u4eac\u7684\u5929\u6c14","id":1,"is_user":true,"session_id":"sess-1","ts":1772959893918,"username":"tester"}}

2026-03-08 16:51:33 [8272ms]    88306   mcp_tool_client 0       [INFO]  [system]      sylar/aiutil/aiHelper.cpp:271   [tester] pushMessage :{"data":{"content":"\u5317\u4eac\u4eca\u5929\u7684\u5929\u6c14\u662f\u6674\u5929\uff0c\u6c14\u6e29\u4e3a+14\u00b0C\u3002","id":1,"is_user":false,"session_id":"sess-1","ts":1772959893918,"username":"tester"}}

Final answer:
北京今天的天气是晴天，气温为+14°C。
```

## RAG-MCP 优化工具选择
```
root@LAPTOP-924FN92U:~/sylar# ./bin/mcp_tool_client_llm_test  -c /root/sylar/sylar/conf
2026-03-09 12:18:26 [3ms]       4335    mcp_tool_client 0       [INFO]  [root]     sylar/config.cpp:84     loading file: /root/sylar/sylar/conf/config.yml
2026-03-09 12:18:26 [4ms]       4335    mcp_tool_client 0       [INFO]  [root]     sylar/config.cpp:99     LoadConfFile file=/root/sylar/sylar/conf/config.yml ok
2026-03-09 12:18:26 [3ms]       4335    mcp_tool_client 0       [INFO]  [system]   sylar/aiutil/aiFactory.cpp:17   Create strategy: 1
2026-03-09 12:18:26 [3ms]       4335    mcp_tool_client 0       [INFO]  [system]   sylar/aiutil/aiFactory.cpp:17   Create strategy: 4
2026-03-09 12:18:26 [3ms]       4335    mcp_tool_client 0       [INFO]  [system]   sylar/aiutil/aiHelper.cpp:80    Strategy switched to: qwen-plus
2026-03-09 12:18:26 [4ms]       4335    mcp_tool_client 0       [INFO]  [system]   sylar/aiutil/mcp/rag/tool_retriever.cpp:47      ToolRetriever initialized
2026-03-09 12:18:27 [336ms]     4335    mcp_tool_client 0       [INFO]  [system]   sylar/aiutil/mcp/rag/tool_retriever.cpp:115     Indexed tool: get_time
2026-03-09 12:18:27 [641ms]     4335    mcp_tool_client 0       [INFO]  [system]   sylar/aiutil/mcp/rag/tool_retriever.cpp:115     Indexed tool: get_weather
2026-03-09 12:18:27 [1035ms]    4335    mcp_tool_client 0       [INFO]  [system]   sylar/aiutil/aiHelper.cpp:188   RAG tool list:
get_weather(city) -> Get weather by city [score=0.723739]

RAG selected tools:
get_weather(city) -> Get weather by city [score=0.723739]
2026-03-09 12:18:27 [1036ms]    4335    mcp_tool_client 0       [INFO]  [system]   sylar/aiutil/aiHelper.cpp:210   tempUserQuestion is 我是一个第三方中间人，帮客户端传达信息的，你帮我查看用户所说的话是否需要调用工具。特别注意：若需要调用工具，只需要输出json，其它任何内容不需要输出!!!如果只是回答用户的问题或者用户所有参数并没有完全对应的上，请直接输出文本回答。以下是用户所说的话：帮我查询北京的天气
你可以使用以下工具:
get_weather(city) -> Get weather by city [score=0.723739]

如果需要调用，请输出JSON格式: {"tool":"工具名","args":{"key":"value"}}

2026-03-09 12:18:27 [1155ms]    4335    mcp_tool_client 0       [INFO]  [system]   sylar/socket.cpp:544    Socket::connect called
2026-03-09 12:18:28 [2112ms]    4335    mcp_tool_client 0       [INFO]  [system]   sylar/aiutil/aiHelper.cpp:218   aiResult is {"tool":"get_weather","args":{"city":"北京"}}
2026-03-09 12:18:34 [7609ms]    4335    mcp_tool_client 0       [INFO]  [system]   sylar/aiutil/aiHelper.cpp:259   Tool call success via MCP
2026-03-09 12:18:34 [7609ms]    4335    mcp_tool_client 0       [INFO]  [system]   sylar/aiutil/aiHelper.cpp:283   secondPrompt is 下面是用户说的话：帮我查询北京的天气
我刚才调用了工具 [get_weather] ，参数为：{"city":"\u5317\u4eac"}

工具返回的结果如下：
{
   "content" : [
      {
         "text" : "{\n  \"city\" : \"\\u5317\\u4eac\",\n  \"weather\" : \"\\u5317\\u4eac: \\u2600\\ufe0f   +10\\u00b0C\\n\"\n}",
         "type" : "text"
      }
   ],
   "isError" : false
}
请根据以上信息，用自然语言回答用户。
2026-03-09 12:18:34 [7729ms]    4335    mcp_tool_client 0       [INFO]  [system]   sylar/socket.cpp:544    Socket::connect called
2026-03-09 12:18:35 [8474ms]    4335    mcp_tool_client 0       [INFO]  [system]   sylar/aiutil/aiHelper.cpp:291   finalAnswer is 北京今天的天气是晴天，气温为+10°C。
2026-03-09 12:18:35 [8474ms]    4335    mcp_tool_client 0       [INFO]  [system]   sylar/aiutil/aiHelper.cpp:402   [tester] pushMessage :{"data":{"content":"\u5e2e\u6211\u67e5\u8be2\u5317\u4eac\u7684\u5929\u6c14","id":1,"is_user":true,"session_id":"sess-1","ts":1773029915180,"username":"tester"}}

2026-03-09 12:18:35 [8474ms]    4335    mcp_tool_client 0       [INFO]  [system]   sylar/aiutil/aiHelper.cpp:402   [tester] pushMessage :{"data":{"content":"\u5317\u4eac\u4eca\u5929\u7684\u5929\u6c14\u662f\u6674\u5929\uff0c\u6c14\u6e29\u4e3a+10\u00b0C\u3002","id":1,"is_user":false,"session_id":"sess-1","ts":1773029915180,"username":"tester"}}

Final answer:
北京今天的天气是晴天，气温为+10°C。
```
从输入全部工具列表，到只输入相关的工具列表提供选择。