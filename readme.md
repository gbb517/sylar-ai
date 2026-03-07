按当前工程的 CMake 结构，编译步骤如下（在 /root/sylar）：

1) 安装依赖（如未装）  
```bash
sudo apt update
sudo apt install -y build-essential cmake libboost-all-dev libyaml-cpp-dev libmysqlclient-dev librabbitmq-dev libssl-dev libjsoncpp-dev
# 如果需要 SimpleAmqpClient，请确保已安装对应 dev 包或已在本机编译并 ldconfig
```

2) 清理旧缓存并生成构建目录  
```bash
rm -rf build CMakeCache.txt CMakeFiles
cmake -S . -B build
```

3) 编译  
```bash
cmake --build build -j"$(nproc)"
```

4) 常用可执行文件  
- 主服务：`./bin/aichat -c ./sylar/conf`  
- 压测 demo：ab_http_server（先在 8020 口监听）

如果 `make` 仍报错，贴出错误日志便于定位。