## 项目描述
Sylar 的核心是一个精密的 基于 fiber 的协程系统，提供轻量级的用户空间调度。框架实现了三态 fiber 模型（READY、RUNNING、TERM），使用 ucontext_t 进行高效的上下文切换 sylar/fiber.h。这使得系统能够处理数百万并发操作，而无需传统线程的开销。

IOManager 通过事件驱动能力扩展了调度器，集成了 epoll 以实现高效的 I/O 多路复用。这种组合使框架能够以最少的资源消耗处理数千个同时的网络连接。

## HTTP 框架
Sylar 提供了完整的 HTTP 实现，包括：

HTTP 服务器：基于 TcpServer 构建，支持 keep-alive 连接和 servlet 分发 sylar/http/http_server.h

Servlet 系统：通过 ServletDispatch 实现灵活的路由和请求处理

HTTP 解析器：使用 http-parser 库实现高性能解析

会话管理：通过 HttpSession 实现有状态连接处理
## 日志和配置
框架具有全面的日志系统，特性包括：

多日志级别：从 FATAL 到 DEBUG，支持自定义格式 sylar/log.h

灵活的输出器：支持 stdout 和文件输出，支持日志轮转

丰富的格式化：线程安全的日志记录，包含 fiber 上下文、时间戳和源位置

配置管理：基于 YAML 的配置，支持自动重载
## AI特性
AI 和聊天功能
Sylar 包含集成的 AI 框架，特性包括：

聊天服务器：专用于 AI 驱动对话的 HTTP 服务器 sylar/chatServer.h

AI 工具：为不同 AI 提供商和策略实现工厂模式

语音处理：集成语音转文字和文字转语音服务

会话管理：多用户、多会话的 AI 对话处理
## 数据库和消息传递
框架提供强大的数据持久化和通信功能：

MySQL 集成：连接池和查询管理

消息队列：RabbitMQ 集成，用于异步处理

资源管理：高效的文件描述符和连接处理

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
## 对比Nginx
```
ab -n 1000000 -c 500 http://127.0.0.1:80
```
结果
```
root@LAPTOP-924FN92U:~/sylar# ab -n 1000000 -c 500 http://127.0.0.1:80/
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


Server Software:        nginx/1.24.0
Server Hostname:        127.0.0.1
Server Port:            80

Document Path:          /
Document Length:        615 bytes

Concurrency Level:      500
Time taken for tests:   129.556 seconds
Complete requests:      1000000
Failed requests:        0
Total transferred:      857000000 bytes
HTML transferred:       615000000 bytes
Requests per second:    7718.69 [#/sec] (mean)
Time per request:       64.778 [ms] (mean)
Time per request:       0.130 [ms] (mean, across all concurrent requests)
Transfer rate:          6459.88 [Kbytes/sec] received

Connection Times (ms)
              min  mean[+/-sd] median   max
Connect:        1   30  18.7     29     645
Processing:     9   35  20.6     34     651
Waiting:        5   16  15.6     10     624
Total:         26   65  23.0     63     666

Percentage of the requests served within a certain time (ms)
  50%     63
  66%     64
  75%     64
  80%     65
  90%     68
  95%     74
  98%     93
  99%    100
 100%    666 (longest request)
```
