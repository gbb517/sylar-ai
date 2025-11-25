#include "aiFactory.h"
#include "sylar/log.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

void StrategyFactory::registerStrategy(const std::string& name, Creator creator){
    MutexType::Lock lock(m_mutex);
    m_creators[name] = std::move(creator);
}

AIStrategy::ptr StrategyFactory::create(const std::string& name){
    MutexType::Lock lock(m_mutex);
    auto it = m_creators.find(name);
    if(it == m_creators.end()){
        SYLAR_LOG_ERROR(g_logger) << "Unknown strategy: " + name ;
    }
    SYLAR_LOG_ERROR(g_logger) << "Create strategy: " << name;
    return it->second(); // 调用注册
}