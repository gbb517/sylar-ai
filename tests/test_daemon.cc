/**
 * @file test_daemon.cc
 * @brief 守护进程测试
 * @version 0.1
 * @date 2021-12-09
 */

#include "sylar/sylar.h"

static Logger::ptr g_logger = SYLAR_LOG_ROOT();

Timer::ptr timer;
int server_main(int argc, char **argv) {
    SYLAR_LOG_INFO(g_logger) << ProcessInfoMgr::GetInstance()->toString();
    IOManager iom(1);
    timer = iom.addTimer(
        1000, []() {
            SYLAR_LOG_INFO(g_logger) << "onTimer";
            static int count = 0;
            if (++count > 10) {
                exit(0); // 1-异常退出会后台运行会重启子进程；0-正常退出不会重启 
            }
        },
        true);
    return 0;
}

int main(int argc, char **argv) {
    // Logger::ptr logger = LoggerMgr::GetInstance()->getLogger("file_test");
    g_logger->addAppender(LogAppender::ptr(new FileLogAppender("mylog.log")));
    return start_daemon(argc, argv, server_main, argc != 1);
}