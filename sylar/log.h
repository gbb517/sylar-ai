#pragma once 

#include <iostream>
#include <string>
#include <memory>
#include <sstream>
#include <fstream>
#include <ostream>
#include <list>
#include <vector>
#include <cstdarg>
#include <time.h>
#include <map>

#include "singleton.h"
#include "mutex.h"
#include "util.h"


// 获取root日志器
#define SYLAR_LOG_ROOT() LoggerMgr::GetInstance()->getRoot()
// 获取指定名称的日志器
#define SYLAR_LOG_NAME(name) LoggerMgr::GetInstance()->getLogger(name)

/*
    * @brief 使用流式方式将日志级别level的日志写入到logger
    * @details 构造一个LogEventWrap对象，包裹包含日志器和日志事件，在对象析构时调用日志器写日志事件
    * @todo 协程id未实现，暂时写0, 运行时间还未设置
*/ 
// std::cout << " SYLAR_LOG_LEVEL " << (level <= logger->getLevel() ? LogLevel::ToString(level) : " NONE ") << std::endl;     
// level <= logger->getLevel() // 测试
#define SYLAR_LOG_LEVEL(logger, level)                                              \
    if(level <= logger->getLevel())                                                 \
        LogEventWrap(logger, LogEvent::ptr(new LogEvent(logger->getName(),          \
            level, __FILE__, __LINE__, GetElapsedMS() - logger->getCreateTime(),    \
            GetThreadId(), GetFiberId(), time(0), GetThreadName())))                \
            .getEvent()->getSS()
            

#define SYLAR_LOG_FATAL(logger) SYLAR_LOG_LEVEL(logger, LogLevel::FATAL)

#define SYLAR_LOG_ALERT(logger) SYLAR_LOG_LEVEL(logger, LogLevel::ALERT)

#define SYLAR_LOG_CRIT(logger) SYLAR_LOG_LEVEL(logger, LogLevel::CRIT)

#define SYLAR_LOG_ERROR(logger) SYLAR_LOG_LEVEL(logger, LogLevel::ERROR)

#define SYLAR_LOG_WARN(logger) SYLAR_LOG_LEVEL(logger, LogLevel::WARN)

#define SYLAR_LOG_NOTICE(logger) SYLAR_LOG_LEVEL(logger, LogLevel::NOTICE)

#define SYLAR_LOG_INFO(logger) SYLAR_LOG_LEVEL(logger, LogLevel::INFO)

#define SYLAR_LOG_DEBUG(logger) SYLAR_LOG_LEVEL(logger, LogLevel::DEBUG)

/*
    * @brief 使用C printf方式将日志级别level的日志写入到logger
    * @details 构造一个LogEventWrap对象，包裹包含日志器和日志事件，在对象析构时调用日志器写日志事件
    * @todo 协程id未实现，暂时写0
*/
#define SYLAR_LOG_FMT_LEVEL(logger, level, fmt, ...)                        \
       if(level <= logger->getLevel())                                      \
        LogEventWrap(logger, LogEvent::ptr(new LogEvent(logger->getName(),  \
            level, __FILE__, __LINE__, GetElapsedMS() - logger->getCreateTime(), \
            GetThreadId(), GetFiberId(), time(0), GetThreadName())))        \
            .getEvent()->printf(fmt, __VA_ARGS__) 

#define SYLAR_LOG_FMT_FATAL(logger, fmt, ...) SYLAR_LOG_FMT_LEVEL(logger, LogLevel::FATAL, fmt, __VA_ARGS__)

#define SYLAR_LOG_FMT_ALERT(logger, fmt, ...) SYLAR_LOG_FMT_LEVEL(logger, LogLevel::ALERT, fmt, __VA_ARGS__)

#define SYLAR_LOG_FMT_CRIT(logger, fmt, ...) SYLAR_LOG_FMT_LEVEL(logger, LogLevel::CRIT, fmt, __VA_ARGS__)

#define SYLAR_LOG_FMT_ERROR(logger, fmt, ...) SYLAR_LOG_FMT_LEVEL(logger, LogLevel::ERROR, fmt, __VA_ARGS__)

#define SYLAR_LOG_FMT_WARN(logger, fmt, ...) SYLAR_LOG_FMT_LEVEL(logger, LogLevel::WARN, fmt, __VA_ARGS__)

#define SYLAR_LOG_FMT_NOTICE(logger, fmt, ...) SYLAR_LOG_FMT_LEVEL(logger, LogLevel::NOTICE, fmt, __VA_ARGS__)

#define SYLAR_LOG_FMT_INFO(logger, fmt, ...) SYLAR_LOG_FMT_LEVEL(logger, LogLevel::INFO, fmt, __VA_ARGS__)

#define SYLAR_LOG_FMT_DEBUG(logger, fmt, ...) SYLAR_LOG_FMT_LEVEL(logger, LogLevel::DEBUG, fmt, __VA_ARGS__)

/*
    日志级别
*/
class LogLevel{
public:
    // 日志级别枚举
    enum Level { 
        /// 致命情况，系统不可用
        FATAL  = 0,
        /// 高优先级情况，例如数据库系统崩溃
        ALERT  = 100,
        /// 严重错误，例如硬盘错误
        CRIT   = 200,
        /// 错误
        ERROR  = 300,
        /// 警告
        WARN   = 400,
        /// 正常但值得注意
        NOTICE = 500,
        /// 一般信息
        INFO   = 600,
        /// 调试信息
        DEBUG  = 700,
        /// 未设置
        NOTSET = 800,
    };   
    //日志级别转字符串
    static const char * ToString(LogLevel::Level level);
    //字符串转日志级别
    static LogLevel::Level FromString(const std::string& str);
};

/*
    日志事件
*/
class LogEvent{
public:
    typedef std::shared_ptr<LogEvent> ptr;
    LogEvent(const std::string &logger_name, LogLevel::Level level, const char* file, int32_t line,
            uint32_t elapse, uint32_t threadId, uint32_t fiberId, time_t time, const std::string &thread_name);
    LogLevel::Level getLevel() const {  return m_level; }
    std::string getContent() const {  return m_ss.str();  }
    const char* getFile() const {  return m_file;  }
    int32_t getLine() const {  return m_line;  }
    uint32_t getElapse() const {  return m_elapse;  }
    uint32_t getThreadId() const {  return m_threadId;  }
    uint32_t getFiberId() const { return m_fiberId;  }
    time_t getTime() const {  return m_time;  }
    const std::string &getThreadName() const { return m_threadName; }
    const std::string &getLoggerName() const { return m_loggerName; } 
    std::stringstream &getSS() {  return m_ss; }
    void printf(const char *fmt, ...);              // C prinf风格写入日志
    void vprintf(const char *fmt, va_list ap);      // C vprintf风格写入日志

private:
    LogLevel::Level m_level;        //日志级别   
    std::stringstream m_ss;         //日志内容，使用stringstream存储，便于流式写入日志
    const char* m_file = nullptr;   //文件名
    int32_t m_line = 0;             //行号
    uint32_t m_elapse = 0;          //程序累计运行毫秒数
    uint32_t m_threadId;            //线程id
    uint32_t m_fiberId;             //协程id
    time_t m_time = 0;              //时间戳
    std::string m_threadName;       //线程名称
    std::string m_loggerName;       //日志器名称
};

/*
    日志格式化
*/
class LogFormatter{
public: 
    typedef std::shared_ptr<LogFormatter> ptr;
    /**
     * @brief 构造函数
     * @param[in] pattern 格式模板，参考sylar与log4cpp
     * @details 模板参数说明：
     * - %%m 消息
     * - %%p 日志级别
     * - %%c 日志器名称
     * - %%d 日期时间，后面可跟一对括号指定时间格式，比如%%d{%%Y-%%m-%%d %%H:%%M:%%S}，这里的格式字符与C语言strftime一致
     * - %%r 该日志器创建后的累计运行毫秒数
     * - %%f 文件名
     * - %%l 行号
     * - %%t 线程id
     * - %%F 协程id
     * - %%N 线程名称
     * - %%% 百分号
     * - %%T 制表符
     * - %%n 换行
     * 
     * 默认格式：%%d{%%Y-%%m-%%d %%H:%%M:%%S}%%T%%t%%T%%N%%T%%F%%T[%%p]%%T[%%c]%%T%%f:%%l%%T%%m%%n
     * 
     * 默认格式描述：年-月-日 时:分:秒 [累计运行毫秒数] \\t 线程id \\t 线程名称 \\t 协程id \\t [日志级别] \\t [日志器名称] \\t 文件名:行号 \\t 日志消息 换行符
    */
    LogFormatter(const std::string &pattern = "%d{%Y-%m-%d %H:%M:%S} [%rms]%T%t%T%N%T%F%T[%p]%T[%c]%T%f:%l%T%m%n");

    //初始化 解析格式模板，提取模板项
    void init();

    //解析错误
    bool isError(){ return m_error;}

    //对日志事件进行格式化，返回格式化日志文本
    std::string format(LogEvent::ptr event);

    //对日志事件进行格式化，返回格式化日志流
    std::ostream &format(std::ostream &os, LogEvent::ptr event);

    //获取pattern
    std::string getPattern() const { return m_pattern; }

    /*
        日志内容格式化项，虚基类，用于派生出不同的格式化项
    */
    class FormatItem{
    public:
        typedef std::shared_ptr<FormatItem> ptr;

        virtual ~FormatItem() {}

        //格式化日志事件
        virtual void format(std::ostream &os, LogEvent::ptr event) = 0;
    };

private:
    //日志格式模板
    std::string m_pattern;
    //是否出错
    bool m_error = false;
    //解析后的格式模板数组
    std::vector<FormatItem::ptr> m_items;
};

/*
    适配器基类--日志输出地（终端/文件）
*/
class LogAppender{
public:
    typedef std::shared_ptr<LogAppender> ptr;
    typedef Spinlock MutexType;         // 自旋锁

    LogAppender(LogFormatter::ptr defult_formatter);
    virtual ~LogAppender(){}
    virtual void log(LogEvent::ptr event) = 0;  //  纯虚

    // 将日志输出目标的配置转成YAML String
    virtual std::string toYamlString() = 0;
    // 获取日志格式器
    LogFormatter::ptr getFormatter();  
    // 设置日志格式器         
    void setFormatter(LogFormatter::ptr val);   

    // 测试用
    // virtual std::string c_name() = 0;

protected:
    // 锁
    MutexType m_mutex;
    // 默认日志格式器
    LogFormatter::ptr m_defaultFormatter;
    // 日志格式器
    LogFormatter::ptr m_formatter;
};

/*
    终端输出Appender
*/
class StdoutLogAppender: public LogAppender{
public:
    typedef std::shared_ptr<StdoutLogAppender> ptr;

    StdoutLogAppender();
    // 写入日志
    void log(LogEvent::ptr event) override;
    std::string toYamlString() override;

    // 测试用 
    // std::string c_name(){ return "StdoutLogAppender"; };
};

/*
    日志文件输出Appender
*/

class FileLogAppender:public LogAppender{
public:
    typedef std::shared_ptr<FileLogAppender> ptr;

    FileLogAppender(const std::string& filename);
    // 写入日志
    void log(LogEvent::ptr event) override;
    // 重新打开日志文件
    bool reopen();
    std::string toYamlString() override;

    // 测试用 
    // std::string c_name(){ return "FileLogAppender"; }

private:
    // 文件路径
    std::string m_filename;
    // 文件流
    std::ofstream m_filestream;
    // 上次重打打开时间
    uint64_t m_lastTime = 0;
    // 文件打开错误标识
    bool m_reopenError = false;
    
};

/*
    日志器 提供log方法用于输出日志事件
*/
class Logger{
public:
    typedef std::shared_ptr<Logger> ptr;
    typedef Spinlock MutexType;

    // 日志器名称 
    Logger(const std::string& name = "root");

    const std::string& getName() const {  return m_name;  };
    void setLevel(LogLevel::Level val) {  m_level = val;  }
    LogLevel::Level getLevel() const { return m_level; }
    const uint64_t &getCreateTime() const { return m_createTime; }

    // 输出日志
    void log(LogEvent::ptr event);
    //新增一个适配器
    void addAppender(LogAppender::ptr appender);  
    //删除一个适配器  
    void delAppender(LogAppender::ptr appender);
    // 清空LogAppender
    void clearAppenders();
    // 将logger信息转为Yaml
    std::string toYamlString();
private:
    MutexType m_mutex;
    std::string m_name;
    //日志器能输出的最大日志级别
    LogLevel::Level m_level; 
    //Appender集合
    std::list<LogAppender::ptr> m_appenders;
    // 创建时间（毫秒）
    uint64_t m_createTime;
};

/*
    日志事件包装器，方便宏定义，内部包含日志事件和日志器
*/
class LogEventWrap{
public:
    LogEventWrap(Logger::ptr logger, LogEvent::ptr event);
    ~LogEventWrap();
    LogEvent::ptr getEvent() const {  return m_event;  }
    std::stringstream& getSS();
private:
    Logger::ptr m_logger;
    LogEvent::ptr m_event;
};

/*
    日志器管理类
*/
class LoggerManager{
public:
    typedef Spinlock MutexType;


    LoggerManager();
    //结合配置模块实现日志模块初始化
    void init();
    //获取指定名称的日志器
    Logger::ptr getLogger(const std::string &name);
    //获取root日志器，等效于getLogger("root")
    Logger::ptr getRoot() { return m_root; }
    //将所有的日志器配置转成YAML String
    std::string toYamlString();
private:
    MutexType m_mutex;
    // 日志器集合
    std::map<std::string, Logger::ptr> m_loggers;
    // root日志器
    Logger::ptr m_root;
};
// 日志器管理类单例
typedef Singleton<LoggerManager> LoggerMgr;

