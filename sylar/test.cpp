#include <iostream>
#include <thread>
#include <chrono>
#include <vector>

#include "log.h"
#include "config.h"
#include "env.h"    

#define YAML_CPP_STATIC_DEFINE
// #define LOG_TEST
#define CONFIG_TEST

//此时我们可以写一个测试类试试
int main(int argc,char** argv){
    
    #ifdef LOG_TEST
    {
        //创建一个日志事件(这里的内容随便定义，因为我们没有真正用到它)
        LogEvent::ptr event(new LogEvent(
            "root", 
            LogLevel::INFO,     //日志级别
            __FILE__,           //文件名称
            __LINE__,           //行号
            123,                //运行时间
            syscall(SYS_gettid),//线程ID syscall(SYS_gettid)
            4,                  //协程ID
            time(0),            //当前时间
            "T1"));             //线程名字
        std::shared_ptr<Logger> lg = SYLAR_LOG_NAME("XYZ");
        // std::shared_ptr<Logger> lg = LoggerMgr::Getinstance()->getLogger("XYZ");
        LogFormatter::ptr formatter(new LogFormatter("%d{%Y-%m-%d %H:%M:%S}%T%t%T%F%T[%p]%T[%c]%T%f:%l%T%m%n"));
        //添加控制台输出适配器
        StdoutLogAppender::ptr stdApd(new StdoutLogAppender());
        StdoutLogAppender::ptr stdApd2(new StdoutLogAppender());
        FileLogAppender::ptr fileApd(new FileLogAppender("test.txt"));
        stdApd->setFormatter(formatter);
        lg->addAppender(stdApd);
        // lm.getRoot()->addAppender(stdApd);
        // lg->log(event); 
        // event->getSS() << "123321";

        SYLAR_LOG_LEVEL(lg, LogLevel::INFO) << " 追加内容";
        SYLAR_LOG_LEVEL(LoggerMgr::Getinstance()->getRoot(), LogLevel::INFO) << " 追加内容";
        // LogEventWrap(lg, event).getSS() << " 追加内容";

        std::this_thread::sleep_for(std::chrono::milliseconds(1000));

        lg->addAppender(fileApd);
        lg->addAppender(stdApd2);
        SYLAR_LOG_LEVEL(lg, LogLevel::INFO) << " 追加内容2";
        std::cout << "=======END=======" << std::endl;  
    }   
    #endif

    #ifdef CONFIG_TEST
    ConfigVar<int>::ptr g_tcp_connect_timeout = Config::Lookup("tcp.connect.timeout", 5000, "tcp connect timeout");
    g_tcp_connect_timeout->addListener([](const int &old_value, const int &new_value){ 
        SYLAR_LOG_INFO(SYLAR_LOG_ROOT()) << "listener function"
        << " old value = " << old_value
        << " , new value = " << new_value; 
    });

    YAML::Node root = YAML::LoadFile("test.yaml");
    Config::LoadFromYaml(root);

    #endif 

    return 0;
}