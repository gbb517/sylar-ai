/**
 * @file test_timer.cc
 * @brief IO协程测试器定时器测试
 * @version 0.1
 * @date 2021-06-19
 */

 #include "sylar/sylar.h"

 static Logger::ptr g_logger = SYLAR_LOG_ROOT();
 
 static int timeout = 1000;
 static Timer::ptr s_timer;
 
 void timer_callback() {
    SYLAR_LOG_INFO(g_logger) << "timer callback, timeout = " << timeout;
    timeout += 1000;
    if(timeout < 5000) {
        s_timer->reset(timeout, true);
    } else {
        s_timer->cancel();
    }
 }
 
 void test_timer() {
    IOManager iom;

    // 循环定时器
    s_timer = iom.addTimer(1000, timer_callback, true);
    // 单次定时器
    iom.addTimer(500, []{
        SYLAR_LOG_INFO(g_logger) << "500ms timeout";
    });

    iom.addTimer(5000, []{
        SYLAR_LOG_INFO(g_logger) << "5000ms timeout";
    });
    // iom.showallTimer();
 }
 
 int main(int argc, char *argv[]) {
    EnvMgr::GetInstance()->init(argc, argv);
    Config::LoadFromConfDir(EnvMgr::GetInstance()->getConfigPath());
    std::cout << "timer begin" << std::endl;
    SYLAR_LOG_INFO(g_logger) << "timer begin";
    test_timer();
    std::cout << "timer end" << std::endl;
    SYLAR_LOG_INFO(g_logger) << "end";

    return 0;
 }