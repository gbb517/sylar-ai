#pragma once 

#include <string>
#include <vector>
#include <utility>
#include <iostream>
#include <sstream>
#include <memory>
#include <functional>
#include <unordered_map>

#include "aiStrategy.h"
#include "sylar/singleton.h"
#include "sylar/mutex.h"

class StrategyFactory{
public:
    typedef Mutex MutexType;
    typedef std::function<AIStrategy::ptr()> Creator;
    
    void registerStrategy(const std::string& name, Creator creator);

    AIStrategy::ptr create(const std::string& name);

    StrategyFactory() = default; 
private:
    /// 注册表
    std::unordered_map<std::string, Creator> m_creators;
    // 互斥锁，保护 m_creators
    MutexType m_mutex;
};

typedef Singleton<StrategyFactory> StrategyFactoryMgr;

template<typename T>
struct StrategyRegister{
    StrategyRegister(const std::string& name){
        StrategyFactoryMgr::GetInstance()->registerStrategy(name, [](){
            AIStrategy::ptr instance = std::make_shared<T>();
            return instance;
        });
    }
};