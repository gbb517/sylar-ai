#include <functional>
#include <typeinfo>
#include <cxxabi.h>

#include "log.h"
#include "mutex.h"
#include "config.h"
#include "env.h"
#include "util.h"


std::unique_ptr<char, decltype(&std::free)> demangledName(const std::type_info &type) {
    int status;
    char *name = abi::__cxa_demangle(type.name(), 0, 0, &status);
    return { name, &free };
}


const char * LogLevel::ToString(LogLevel::Level level){
    switch (level)
    {
#define XX(name) case LogLevel::name: return #name;
        XX(FATAL);
        XX(ALERT);
        XX(CRIT);
        XX(ERROR);
        XX(WARN);
        XX(NOTICE);
        XX(INFO);
        XX(DEBUG);
#undef XX
        default:
            return "NOTSET";
    }
    return "NOTSET";
}

LogLevel::Level LogLevel::FromString(const std::string& str){
#define XX(level, v) if(str == #v) { return LogLevel::level; }
    XX(FATAL, fatal);
    XX(ALERT, alert);
    XX(CRIT, crit);
    XX(ERROR, error);
    XX(WARN, warn);
    XX(NOTICE, notice);
    XX(INFO, info);
    XX(DEBUG, debug);

    XX(FATAL, FATAL);
    XX(ALERT, ALERT);
    XX(CRIT, CRIT);
    XX(ERROR, ERROR);
    XX(WARN, WARN);
    XX(NOTICE, NOTICE);
    XX(INFO, INFO);
    XX(DEBUG, DEBUG);
#undef XX
    return LogLevel::NOTSET;
}

LogEvent::LogEvent(const std::string &logger_name, LogLevel::Level level, const char* file, int32_t line,
    uint32_t elapse, uint32_t threadId, uint32_t fiberId, time_t time, const std::string &thread_name)
    : m_level(level)
    , m_file(file)
    , m_line(line)
    , m_elapse(elapse)
    , m_threadId(threadId)
    , m_fiberId(fiberId)
    , m_time(time)
    , m_threadName(thread_name)
    , m_loggerName(logger_name){
}
// C prinf风格写入日志
void LogEvent::printf(const char *fmt, ...){
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
}           

// C vprintf风格写入日志
void LogEvent::vprintf(const char *fmt, va_list ap){
    char* buf = nullptr;    
    int len = vasprintf(&buf, fmt, ap);
    if(len != -1){
        m_ss << std::string(buf, len);
        free(buf);
    }
}    

/*
    模板字符对应的日志输出类
*/
class MessageFormatItem : public LogFormatter::FormatItem{
public:
    MessageFormatItem(const std::string &fmt){ }
    void format(std::ostream &os, LogEvent::ptr event) override {
        os << event->getContent();
    }
};

class LevelFormatItem : public LogFormatter::FormatItem {
public:
    LevelFormatItem(const std::string &str) {}
    void format(std::ostream &os, LogEvent::ptr event) override {
        os << LogLevel::ToString(event->getLevel());
    }
};

class ElapseFormatItem : public LogFormatter::FormatItem {
public:
    ElapseFormatItem(const std::string &str) {}
    void format(std::ostream &os, LogEvent::ptr event) override {
        os << event->getElapse();
    }
};

class LoggerNameFormatItem : public LogFormatter::FormatItem {
public:
    LoggerNameFormatItem(const std::string &str) {}
    void format(std::ostream &os, LogEvent::ptr event) override {
        os << event->getLoggerName();
    }
};

class ThreadIdFormatItem : public LogFormatter::FormatItem {
public:
    ThreadIdFormatItem(const std::string &str) {}
    void format(std::ostream &os, LogEvent::ptr event) override {
        os << event->getThreadId();
    }
};

class FiberIdFormatItem : public LogFormatter::FormatItem {
public:
    FiberIdFormatItem(const std::string &str) {}
    void format(std::ostream &os, LogEvent::ptr event) override {
        os << event->getFiberId();
    }
};

class ThreadNameFormatItem : public LogFormatter::FormatItem {
public:
    ThreadNameFormatItem(const std::string &str) {}
    void format(std::ostream &os, LogEvent::ptr event) override {
        os << event->getThreadName();
    }
};

class DateTimeFormatItem : public LogFormatter::FormatItem {
public:
    DateTimeFormatItem(const std::string &format = "%Y-%m-%d %H:%M:%S")
    :m_format(format) {
        if(m_format.empty()){
            m_format = "%Y-%m-%d %H:%M:%S"; // 默认
        }
    }

    void format(std::ostream &os, LogEvent::ptr event) override {
        struct tm tm;
        time_t time = event->getTime();
        localtime_r(&time, &tm);
        char buf[64];
        strftime(buf, sizeof(buf), m_format.c_str(), &tm);
        os << buf;
    }

private:
    std::string m_format;
};

class FileNameFormatItem : public LogFormatter::FormatItem {
public:
    FileNameFormatItem(const std::string &str) {}
    void format(std::ostream &os, LogEvent::ptr event) override {
        os << event->getFile();
    }
};

class LineFormatItem : public LogFormatter::FormatItem {
public:
    LineFormatItem(const std::string &str) {}
    void format(std::ostream &os, LogEvent::ptr event) override {
        os << event->getLine();
    }
};

class NewLineFormatItem : public LogFormatter::FormatItem {
public:
    NewLineFormatItem(const std::string &str) {}
    void format(std::ostream &os, LogEvent::ptr event) override {
        os << std::endl;
    }
};

class StringFormatItem : public LogFormatter::FormatItem {
public:
    StringFormatItem(const std::string& str)
        :m_string(str) {}
    void format(std::ostream& os, LogEvent::ptr event) override {
        os << m_string;
    }
private:
    std::string m_string;
};

class TabFormatItem : public LogFormatter::FormatItem {
public:
    TabFormatItem(const std::string &str) {}
    void format(std::ostream &os, LogEvent::ptr event) override {
        os << "\t";
    }
};

class PercentSignFormatItem : public LogFormatter::FormatItem {
public:
    PercentSignFormatItem(const std::string &str) {}
    void format(std::ostream &os, LogEvent::ptr event) override {
        os << "%";
    }
};

LogFormatter::LogFormatter(const std::string &pattern)
    : m_pattern(pattern){
    init();
}

/*
    - 简单的状态机判断，提取pattern中的常规字符和模式字符
    - 解析的过程就是从头到尾遍历，根据状态标志决定当前字符是常规字符还是模式字符
    - 一共有两种状态，即正在解析常规字符和正在解析模板转义字符
    - 比较麻烦的是%d，后面可以接一对大括号指定时间格式，比如%d{%Y-%m-%d %H:%M:%S}，这个状态需要特殊处理
    - 一旦状态出错就停止解析，并设置错误标志，未识别的pattern转义字符也算出错
*/
void LogFormatter::init(){
    // 按顺序解析
    // 每个pattern包括一个整数类型和一个字符串，类型为0表示该pattern是常规字符串，为1表示该pattern需要转义
    // 日期用单独dataformat表示
    std::vector<std::pair<int, std::string>> patterns;
    // 临时存储常规字符串
    std::string tmp;
    // 日期格式字符串,%d后续的内容
    std::string dataFormat;
    // 是否解析出错
    bool error = false;

    // 是否正在解析常规字符，初始时为true
    bool parsing_string = true;

    size_t i = 0;
    while(i < m_pattern.size()){
        std::string c = std::string(1, m_pattern[i]);
        if(c == "%"){   // 遇到%，说明可能是模板字符
            if(parsing_string){
                parsing_string = false; // 下一个是模板字符
                if(!tmp.empty()){       // 如果还要常规字符剩余
                    // 常规字符-0
                    patterns.push_back(std::make_pair(0, tmp));
                }
                tmp.clear();
                i++;
                continue;
            }else{
                // 多个%,为转义字符
                patterns.push_back(std::make_pair(1, c));
                parsing_string = true;  // 在解析模板字符时遇到%，表示这里是一个%转义
                i++;
                continue;
            }   
        }else{
            if(parsing_string){         // 说明是常规字符
                tmp += c;
                i++;
                continue;
            }else{                      // 模板字符
                patterns.push_back(std::make_pair(1, c));   // 直接放入
                parsing_string = true;                      // 状态变为解析常规字符

                if(c != "d"){   
                    i++;
                    continue;
                }
                // 日期单独处理
                i++;
                if(i < m_pattern.size() && m_pattern[i] != '{'){    // 说明时间没有特殊要求
                    continue; 
                }
                i++;
                while(i < m_pattern.size() && m_pattern[i] != '}'){
                    // 保存中间的所有内容
                    dataFormat.push_back(m_pattern[i]);
                    i++;
                }
                if(m_pattern[i] != '}') {
                    // %d后面的大括号没有闭合，直接报错
                    std::cout << "[ERROR] LogFormatter::init() " << "pattern: [" << m_pattern << "] '{' not closed" << std::endl;
                    error = true;
                    break;
                }
                i++;
                continue;
            }
        }
    } // end while(i < m_pattern.size())

    if(error) {
        m_error = true;
        return;
    }

    // 模板解析结束之后剩余的常规字符也要算进去
    if(!tmp.empty()) {
        patterns.push_back(std::make_pair(0, tmp));
        tmp.clear();
    }

    // 创建模板字符与日志格式输出类绑定
    static std::map<std::string, std::function<FormatItem::ptr(const std::string& str)> > s_format_items = {
    #define XX(str, C) {#str, [](const std::string& fmt) { return FormatItem::ptr(new C(fmt));}}
    // 宏定义 模板字符对应相应的日志输出类, 作为map元素提供后续查找
        XX(m, MessageFormatItem),           // m:消息
        XX(p, LevelFormatItem),             // p:日志级别
        XX(c, LoggerNameFormatItem),        // c:日志器名称
        // XX(d, DateTimeFormatItem),          // d:日期时间
        XX(r, ElapseFormatItem),            // r:累计毫秒数
        XX(f, FileNameFormatItem),          // f:文件名
        XX(l, LineFormatItem),              // l:行号
        XX(t, ThreadIdFormatItem),          // t:线程号
        XX(F, FiberIdFormatItem),           // F:协程号
        XX(N, ThreadNameFormatItem),        // N:线程名称
        XX(%, PercentSignFormatItem),       // %:百分号
        XX(T, TabFormatItem),               // T:制表符
        XX(n, NewLineFormatItem),           // n:换行符
    #undef XX
    };
    
    // for(auto s:s_format_items){
    //     std::cout << s.first << ":" << demangledName(typeid(s.second)) << std::endl;
    // }
    

    for(auto &v : patterns){
        // std::cout << v.second << " " ;
        if(v.first == 0){
            // 常规字符
            m_items.push_back(FormatItem::ptr(new StringFormatItem(v.second)));
        }else if(v.second == "d"){
            m_items.push_back(FormatItem::ptr(new DateTimeFormatItem(dataFormat)));
        }else{
            auto it = s_format_items.find(v.second);
            if(it == s_format_items.end()){
                std::cout << "[ERROR] LogFormatter::init() " << "pattern: [" << m_pattern << "] " << 
                "unknown format item: " << v.second << std::endl;
                error = true;
                break;
            }else{
                m_items.push_back(it->second(v.second));
            }
        }
    }

    if(error) {
        m_error = true;
        return;
    }
}

std::string LogFormatter::format(LogEvent::ptr event){
    std::stringstream ss;
    for(auto &it : m_items){
        it->format(ss, event);   //输出内容
    }
    return ss.str();
}

std::ostream &LogFormatter::format(std::ostream &os, LogEvent::ptr event){
    // 流式输出
    for(auto &it : m_items){
        it->format(os, event);   //调用子类对应的format格式输出内容
    }
    return os;      // 可以继续输出
}

LogAppender::LogAppender(LogFormatter::ptr defult_formatter)
    : m_defaultFormatter(defult_formatter){
}

LogFormatter::ptr LogAppender::getFormatter(){
    // 确保外部要加锁
    // MutexType::Lock lock(m_mutex);
    return m_formatter ? m_formatter : m_defaultFormatter;
}

void LogAppender::setFormatter(LogFormatter::ptr val){
    MutexType::Lock lock(m_mutex);
    m_formatter = val;
}

StdoutLogAppender::StdoutLogAppender()
    : LogAppender(LogFormatter::ptr(new LogFormatter)) {
    // std::cout << "StdoutLogAppender(): " << this->m_defaultFormatter->getPattern() << std::endl;
}

void StdoutLogAppender::log(LogEvent::ptr event){
    MutexType::Lock lock(m_mutex);
    // std::cout << "log ..." << std::endl;
    if(m_formatter){
        m_formatter->format(std::cout, event);
    }else{
        m_defaultFormatter->format(std::cout, event);
    }
}

std::string StdoutLogAppender::toYamlString() {
    MutexType::Lock lock(m_mutex);

    YAML::Node node;
    node["type"] = "StdoutLogAppender";
    node["pattern"] = getFormatter()->getPattern();
    
    std::stringstream ss;
    ss << node;
    return ss.str();
}

FileLogAppender::FileLogAppender(const std::string& filename)
    :LogAppender(LogFormatter::ptr(new LogFormatter)),
    m_filename(filename){   
    reopen();
    if(m_reopenError){
        std::cout << "reopen file " << m_filename << " error" << std::endl;
    }
}

void FileLogAppender::log(LogEvent::ptr event){
    uint64_t now = event->getTime();
    // 如果一个日志事件距离上次写日志超过3秒，那就重新打开一次日志文件(防止关闭了)
    if(now >= (m_lastTime + 3)){
        reopen();
        if(m_reopenError){
            std::cout << "reopen file " << m_filename << " error" << std::endl;
        }
        m_lastTime = now;
    }
    if(m_reopenError)
        return;

    MutexType::Lock lock(m_mutex);
    if(m_formatter){
        // 特殊格式
        // 返回std::ostream & 判断是否成功输入
        if(!m_formatter->format(m_filestream, event)){
            std::cout << "[ERROR] FileLogAppender::log() format error" << std::endl;
        }
    }else{
        if(!m_defaultFormatter->format(m_filestream, event)) {
            std::cout << "[ERROR] FileLogAppender::log() format error" << std::endl;
        }
    }
}

bool FileLogAppender::reopen(){
    // 加锁
    MutexType::Lock lock(m_mutex);
    // 关闭现有文件流（如果已打开）
    if(m_filestream){
        m_filestream.close();
    }

    m_filestream.open(m_filename, std::ios::app);   // 追加模式
    // 检查是否打开成功，并更新错误状态
    m_reopenError = !m_filestream;  // 失败时为true
    return !m_reopenError;

}

std::string FileLogAppender::toYamlString() {
    MutexType::Lock lock(m_mutex);

    YAML::Node node;
    node["type"] = "FileLogAppender";
    node["file"] = m_filename;
    node["pattern"] = getFormatter()->getPattern();
    std::stringstream ss;
    ss << node;
    return ss.str();
}

Logger::Logger(const std::string& name)
  : m_name(name)
  , m_level(LogLevel::INFO)
//   , m_level(LogLevel::DEBUG)     // 测试
  , m_createTime(GetElapsedMS()){
}

void Logger::log(LogEvent::ptr event){
    //如果想要查看的级别大于等于当前日志器能查看的级别，那么才进行输出
    if(event->getLevel() <= m_level){
        for(auto& i : m_appenders) {
            i->log(event);
        }
    }
}

void Logger::addAppender(LogAppender::ptr appender){
    MutexType::Lock lock(m_mutex);
    m_appenders.push_back(appender);
}

void Logger::delAppender(LogAppender::ptr appender){
    MutexType::Lock lock(m_mutex);
    for(auto it = m_appenders.begin(); it != m_appenders.end(); it++){
        if(*it == appender){
            m_appenders.erase(it);
            break;
        }
    }
}

void Logger::clearAppenders(){
    MutexType::Lock lock(m_mutex);
    m_appenders.clear();
}

std::string Logger::toYamlString() {
    MutexType::Lock lock(m_mutex);
    YAML::Node node;
    node["name"] = m_name;
    node["level"] = LogLevel::ToString(m_level);
    for(auto &i : m_appenders) {
        node["appenders"].push_back(YAML::Load(i->toYamlString()));
    }
    std::stringstream ss;
    ss << node;
    return ss.str();
}

LogEventWrap::LogEventWrap(Logger::ptr logger, LogEvent::ptr event)
    :m_logger(logger), m_event(event){

}

LogEventWrap::~LogEventWrap(){
    m_logger->log(m_event);
}

std::stringstream& LogEventWrap::getSS(){
    return m_event->getSS();
}

LoggerManager::LoggerManager(){
    m_root.reset(new Logger("root"));
    m_root->addAppender(LogAppender::ptr(new StdoutLogAppender));   // 控制台输出
    m_loggers[m_root->getName()] = m_root;
    init(); 
}

void LoggerManager::init(){
}

// 如果指定名称的日志器未找到，那会就新创建一个，但是新创建的Logger是不带Appender的，
Logger::ptr LoggerManager::getLogger(const std::string &name){
    MutexType::Lock lock(m_mutex);
    auto it = m_loggers.find(name);
    if(it != m_loggers.end()){
        return it->second;
    }

    Logger::ptr new_log(new Logger(name));

    // 测试加入Appender
    new_log->addAppender(LogAppender::ptr(new StdoutLogAppender));   // 控制台输出

    m_loggers[name] = new_log;
    
    return new_log;
}

std::string LoggerManager::toYamlString(){
    MutexType::Lock lock(m_mutex);
    YAML::Node node;
    std::cout << m_loggers.size() << std::endl;
    for(auto& i : m_loggers) {
        std::cout << i.second->getName() << std::endl;
        node.push_back(YAML::Load(i.second->toYamlString()));
        
    }
    std::stringstream ss;
    ss << node;
    return ss.str();
}