
#include "sylar/sylar.h"

#include <iostream>
#include <unistd.h>

Logger::ptr g_logger = SYLAR_LOG_ROOT(); // 默认INFO级别

uint32_t bits2decimal(uint32_t bits) {
    return (1 << (sizeof(uint32_t) * 8 - bits)) - 1;
}


int main(int argc, char *argv[]) {
    
    EnvMgr::GetInstance()->init(argc, argv);
    Config::LoadFromConfDir(EnvMgr::GetInstance()->getConfigPath());

    std::cout << "test log begin... " << std::endl;

    SYLAR_LOG_FATAL(g_logger) << "fatal msg";
    SYLAR_LOG_ERROR(g_logger) << "err msg";
    SYLAR_LOG_INFO(g_logger) << "info msg";
    SYLAR_LOG_DEBUG(g_logger) << "debug msg";

    SYLAR_LOG_FMT_FATAL(g_logger, "fatal %s:%d", __FILE__, __LINE__);
    SYLAR_LOG_FMT_ERROR(g_logger, "err %s:%d", __FILE__, __LINE__);
    SYLAR_LOG_FMT_INFO(g_logger, "info %s:%d", __FILE__, __LINE__);
    SYLAR_LOG_FMT_DEBUG(g_logger, "debug %s:%d", __FILE__, __LINE__);
   
    sleep(1);
    SetThreadName("brand_new_thread");

    g_logger->setLevel(LogLevel::WARN);
    SYLAR_LOG_FATAL(g_logger) << "fatal msg";
    SYLAR_LOG_ERROR(g_logger) << "err msg";
    SYLAR_LOG_INFO(g_logger) << "info msg"; // 不打印
    SYLAR_LOG_DEBUG(g_logger) << "debug msg"; // 不打印


    FileLogAppender::ptr fileAppender(new FileLogAppender("./log.txt"));
    g_logger->addAppender(fileAppender);

    SYLAR_LOG_FATAL(g_logger) << "fatal msg";
    SYLAR_LOG_ERROR(g_logger) << "err msg";
    SYLAR_LOG_INFO(g_logger) << "info msg"; // 不打印
    SYLAR_LOG_DEBUG(g_logger) << "debug msg"; // 不打印

    Logger::ptr test_logger = SYLAR_LOG_NAME("test_logger");
    StdoutLogAppender::ptr appender(new StdoutLogAppender);
    LogFormatter::ptr formatter(new LogFormatter("%d:%rms%T%p%T%c%T%f:%l %m%n")); // 时间：启动毫秒数 级别 日志名称 文件名：行号 消息 换行
    appender->setFormatter(formatter);
    test_logger->addAppender(appender);
    test_logger->setLevel(LogLevel::WARN);

    SYLAR_LOG_ERROR(test_logger) << "err msg";
    SYLAR_LOG_INFO(test_logger) << "info msg"; // 不打印

    // 输出全部日志器的配置
    g_logger->setLevel(LogLevel::INFO);
    
    SYLAR_LOG_INFO(g_logger) << "logger config:" << LoggerMgr::GetInstance()->toYamlString();

    // std::cout << bits2decimal(1) << std::endl;
    // std::cout << ~bits2decimal(3) << std::endl;
    // std::cout << bits2decimal(24) << std::endl;
    uint32_t num;
    std::cin >> num;
    std::cout << bits2decimal(num) << std::endl;
    std::cout << ~bits2decimal(num) << std::endl;
    return 0;
}

