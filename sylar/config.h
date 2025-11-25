#pragma once

#include <iostream>
#include <string>
#include <memory>
#include <sstream>
#include <boost/lexical_cast.hpp>
#include <yaml-cpp/yaml.h>
#include <vector>
#include <list>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <functional>

#include "log.h"
#include "mutex.h"

/*
    配置变量的基类
*/
class ConfigVarBase{
public:
    typedef std::shared_ptr<ConfigVarBase> ptr;

    /*
        输入： 配置参数名称[0-9a-z_.]、相应描述
    */
    ConfigVarBase(const std::string &name, const std::string &description = "")
        :m_name(name)
        , m_description(description){
        // 将 m_name 全部转换为小写
        std::transform(m_name.begin(), m_name.end(), m_name.begin(), ::tolower);
    }

    virtual ~ConfigVarBase() {}

    // 返回配置参数名称
    const std::string& getName() const { return m_name; }

    // 返回配置参数的描述
    const std::string& getDescription() const { return m_description; }

    // 转成字符串
    virtual std::string toString() = 0;

    // 从字符串初始化值--返回是否转换成功
    virtual bool fromString(const std::string &val) = 0;

    // 返回配置参数值的类型名称
    virtual std::string getTypeName() const = 0;

protected:                      //保证子类可以使用
    // 配置参数的名称   
    std::string m_name;
    // 配置参数的描述
    std::string m_description;
};

/*
    类型转换模板类(F 源类型, T 目标类型)--仿函数
*/
template<typename F, typename T>
class LexicalCast{
public:
    T operator()(const F &v){
        return boost::lexical_cast<T>(v);
    }
};

/*
    类型转换模板类片特化(YAML String 转换成 std::vector<T>)
*/
template<typename T>
class LexicalCast<std::string, std::vector<T>>{
public:
    std::vector<T> operator()(const std::string& v){
        YAML::Node node = YAML::Load(v);
        typename std::vector<T> vec;
        std::stringstream ss;
        for(size_t i = 0; i < node.size(); i++){
            ss.str("");
            ss << node[i];
            vec.push_back(LexicalCast<std::string, T>()(ss.str()));
        }
        return vec;
    }
};

/*
    类型转换模板类片特化(std::vector<T> 转换成 YAML String)
*/
template<typename T>
class LexicalCast<std::vector<T>, std::string>{
public:
    std::string operator()(const std::vector<T> &v){
        // 序列形式
        YAML::Node node(YAML::NodeType::Sequence);
        for(auto& i : v){
            // 将每个 vector 元素转换为 YAML string
            node.push_back(YAML::Load(LexicalCast<T, std::string>()(i)));
        }
        std::stringstream ss;
        ss << node;
        return ss.str();
    }    
};

/*
    类型转换模板类片特化(YAML String 转换成 std::list<T>)
*/
template<typename T>
class LexicalCast<std::string, std::list<T>>{
public:
    std::list<T> operator()(const std::string& v){
        YAML::Node node = YAML::Load(v);
        typename std::list<T> vec;
        std::stringstream ss;
        for(size_t i = 0; i < node.size(); ++i){
            ss.str("");
            ss << node[i];
            vec.push_back(LexicalCast<std::string, T>()(ss.str()));
        }
        return vec;
    }
};

/*
    类型转换模板类片特化(std::list<T> 转换成 YAML String)
*/
template <typename T>
class LexicalCast<std::list<T>, std::string> {
public:
    std::string operator()(const std::list<T> &v) {
        YAML::Node node(YAML::NodeType::Sequence);
        for (auto &i : v) {
            node.push_back(YAML::Load(LexicalCast<T, std::string>()(i)));
        }
        std::stringstream ss;
        ss << node;
        return ss.str();
    }
};

/*
    类型转换模板类片特化(YAML String 转换成 std::set<T>)
*/
template<typename T>
class LexicalCast<std::string, std::set<T>>{
public:
    std::set<T> operator()(const std::string& v){
        YAML::Node node = YAML::Load(v);
        typename std::set<T> vec;
        std::stringstream ss;
        for(size_t i = 0; i < node.size(); ++i){
            ss.str("");
            ss << node[i];
            vec.insert(LexicalCast<std::string, T>()(ss.str()));
        }
        return vec;
    }
};

/*
    类型转换模板类片特化(std::set<T> 转换成 YAML String)
*/
template <typename T>
class LexicalCast<std::set<T>, std::string> {
public:
    std::string operator()(const std::set<T> &v) {
        YAML::Node node(YAML::NodeType::Sequence);
        for (auto &i : v) {
            node.push_back(YAML::Load(LexicalCast<T, std::string>()(i)));
        }
        std::stringstream ss;
        ss << node;
        return ss.str();
    }
};

/*
    类型转换模板类片特化(YAML String 转换成 std::unordered_set<T>)
*/
template<typename T>
class LexicalCast<std::string, std::unordered_set<T>>{
public:
    std::unordered_set<T> operator()(const std::string& v){
        YAML::Node node = YAML::Load(v);
        typename std::unordered_set<T> vec;
        std::stringstream ss;
        for(size_t i = 0; i < node.size(); ++i){
            ss.str("");
            ss << node[i];
            vec.insert(LexicalCast<std::string, T>()(ss.str()));
        }
        return vec;
    }
};

/*
    类型转换模板类片特化(std::unordered_set<T> 转换成 YAML String)
*/
template <typename T>
class LexicalCast<std::unordered_set<T>, std::string> {
public:
    std::string operator()(const std::unordered_set<T> &v) {
        YAML::Node node(YAML::NodeType::Sequence);
        for (auto &i : v) {
            node.push_back(YAML::Load(LexicalCast<T, std::string>()(i)));
        }
        std::stringstream ss;
        ss << node;
        return ss.str();
    }
};

/*
    类型转换模板类片特化(YAML String 转换成 std::map<std::string, T>)
*/
template <typename T>
class LexicalCast<std::string, std::map<std::string, T>>{
public:
    std::map<std::string, T> operator()(const std::string& v){
        YAML::Node node = YAML::Load(v);
        typename std::map<std::string, T> vec;
        std::stringstream ss;
        for(auto it = node.begin(); it != node.end(); it++){
            ss.str("");
            ss << it->second;
            // map 存入 node中的string 和 对应的类型v
            vec.insert(std::make_pair(it->first.Scalar(), LexicalCast<std::string, T>()(ss.str())));
        }
        return vec;
    }
};

/*
    类型转换模板类片特化(std::map<std::string, T> 转换成 YAML String)
*/
template <typename T>
class LexicalCast<std::map<std::string, T>, std::string>{
public:
    std::string operator()(const std::map<std::string, T> &v){
        YAML::Node node(YAML::NodeType::Sequence);
        for(auto& it : v){
            node[it.first] = YAML::Load(LexicalCast<T, std::string>()(it.second));
            
        }
        std::stringstream ss;
        ss << node;
        return ss.str();
    }
};

/*
    类型转换模板类片特化(YAML String 转换成 std::unordered_map<std::string, T>)
*/
template <typename T>
class LexicalCast<std::string, std::unordered_map<std::string, T>>{
public:
    std::unordered_map<std::string, T> operator()(const std::string& v){
        YAML::Node node = YAML::Load(v);
        typename std::unordered_map<std::string, T> vec;
        std::stringstream ss;
        for(auto it = node.begin(); it != node.end(); it++){
            ss.str("");
            ss << it->second;
            // map 存入 node中的string 和 对应的类型v
            vec.insert(std::make_pair(it->first.Scalar(), LexicalCast<std::string, T>()(ss.str())));
        }
        return vec;
    }
};

/*
    类型转换模板类片特化(std::unordered_map<std::string, T> 转换成 YAML String)
*/
template <typename T>
class LexicalCast<std::unordered_map<std::string, T>, std::string>{
public:
    std::string operator()(const std::unordered_map<std::string, T> &v){
        YAML::Node node(YAML::NodeType::Sequence);
        for(auto& it : v){
            node[it.first] = YAML::Load(LexicalCast<T, std::string>()(it.second));
            
        }
        std::stringstream ss;
        ss << node;
        return ss.str();
    }

};

/*
    配置参数模板子类,保存对应类型的参数值
    @details    T 参数的具体类型
                FromStr 从std::string转换成T类型的仿函数
                ToStr 从T转换成std::string的仿函数
                std::string 为YAML格式的字符串
*/
template <typename T, typename FromStr = LexicalCast<std::string, T>, typename ToStr = LexicalCast<T, std::string>>
class ConfigVar : public ConfigVarBase {
public:
    typedef RWMutex RWMutexType;
    typedef std::shared_ptr<ConfigVar> ptr;
    // 回调函数
    typedef std::function<void(const T &old_value, const T &new_value)> on_change_cb; 

    // 通过参数名,参数值,描述构造ConfigVar
    ConfigVar(const std::string &name, const T& default_val, const std::string& default_desc = "")
        : ConfigVarBase(name, default_desc)
        , m_val(default_val){
    }

    // 将参数值转换成YAML String
    std::string toString() override{
        try{
            RWMutexType::ReadLock lock(m_mutex);
            return ToStr()(m_val);
        }catch(std::exception &e){
            SYLAR_LOG_ERROR(SYLAR_LOG_ROOT()) << "ConfigVar::toString exception "
                                              << e.what() << " convert: " << typeid(m_val).name() << " to string"
                                              << " name=" << m_name;
        }
        return "";
    }

    // 从YAML String 转成参数的值
    bool fromString(const std::string &val) override {
        try{
            setValue(FromStr()(val));
        }catch(std::exception &e){
            SYLAR_LOG_ERROR(SYLAR_LOG_ROOT())   << "ConfigVar::fromString exception "
                                                << e.what() << " convert: string to " << typeid(m_val).name()
                                                << " name=" << m_name
                                                << " - " << val;
        }
        return false;
    }

    // 获取当前参数的值
    const T getValue(){
        RWMutexType::ReadLock lock(m_mutex);
        return m_val;
    }

    // 设置当前参数的值
    void setValue(const T& v){
        {    
            RWMutexType::ReadLock lock(m_mutex);
            // 这里有比较运算，需要在自定义类中重载 ==
            if (v == m_val){
                return;
            }
            for (auto &i : m_cbs){
                // 挨个执行回调函数，类似于观察者模式
                i.second(m_val, v);
            }
        }
        RWMutexType::WriteLock lock(m_mutex);
        // 赋值
        m_val = v;
    }

    // 返回参数值的类型名称(typeinfo)
    std::string getTypeName() const override { return typeid(m_val).name(); }

    // 添加变化回调函数--返回该回调函数对应的唯一id,用于删除回调
    uint64_t addListener(on_change_cb cb){
        static uint64_t s_fun_id = 0;       // 每个回调对应id
        RWMutexType::WriteLock lock(m_mutex);
        ++s_fun_id;
        m_cbs[s_fun_id] = cb;
        return s_fun_id;
    }

    // 删除回调函数
    void delListener(uint64_t key){
        RWMutexType::WriteLock lock(m_mutex);
        m_cbs.erase(key);
    }

    // 获取回调函数
    on_change_cb getListener(uint64_t key){
        RWMutexType::ReadLock lock(m_mutex);
        return m_cbs.find(key) != m_cbs.end() ? m_cbs.find(key)->second : nullptr;
    }

    // 清理所有的回调函数
    void clearListener(){
        RWMutexType::WriteLock lock(m_mutex);
        m_cbs.clear();
    }


private:
    T m_val;
    RWMutexType m_mutex;
    //变更回调函数组, uint64_t key,要求唯一，一般可以用hash--当配置变更调用回调函数通知调用者
    //调用者map
    std::map<uint64_t, on_change_cb> m_cbs;
    
};


/*
    ConfigVar的管理类
        创建配置对应内容和访问
*/
class Config{
public:
    typedef std::unordered_map<std::string, ConfigVarBase::ptr> ConfigVarMap;
    typedef RWMutex RWMutexType;

    /* 获取/创建对应参数名的配置参数
            获取参数名为name的配置参数,如果存在直接返回
            如果不存在,创建参数配置并用default_value赋值
            返回对应的配置参数,如果参数名存在但是类型不匹配则返回nullptr
    */
    template<typename T>
    static typename ConfigVar<T>::ptr Lookup(const std::string& name, 
            const T& default_val, const std::string& description = ""){

            RWMutexType::WriteLock lock(GetMutex());

            // printMap();
            auto it = GetDatas().find(name);
            if(it != GetDatas().end()){
                // ConfigVarBase::ptr 转换为 ConfigVar<T>
                auto tmp = std::dynamic_pointer_cast<ConfigVar<T>>(it->second);
                if(tmp){
                    // 找到
                    // SYLAR_LOG_INFO(SYLAR_LOG_ROOT()) << "Lookup name=" << name << " exists";
                    return tmp;
                }else{
                    SYLAR_LOG_ERROR(SYLAR_LOG_ROOT())   << "Lookup name=" << name << " exists but type not "
                                                        << typeid(T).name() << " real_type=" << it->second->getTypeName()
                                                        << " " << it->second->toString();
                    return nullptr;
                }
            }

            // 查找配置名的内容是否符合要求
            if (name.find_first_not_of("abcdefghikjlmnopqrstuvwxyz._012345678") != std::string::npos) {
                SYLAR_LOG_ERROR(SYLAR_LOG_ROOT()) << "Lookup name invalid " << name;
                throw std::invalid_argument(name);
            }
            // 创建
            typename ConfigVar<T>::ptr v(new ConfigVar<T>(name, default_val, description));
            GetDatas()[name] = v;
            // printMap();
            return v;
        }

        // 获取配置内容
        template<typename T>
        static typename ConfigVar<T>::ptr Lookup(const std::string& name){
            RWMutexType::ReadLock lock(GetMutex());
            auto it = GetDatas().find(name);
            if(it == GetDatas().end()){
                return nullptr;
            }
            // 强转
            return std::dynamic_pointer_cast<ConfigVar<T>>(it->second);
        }

        // 加载Yaml文件内配置（覆盖基本配置）
        static void LoadFromYaml(const YAML::Node &root);

        // 加载path文件夹里面的配置文件
        static void LoadFromConfDir(const std::string& path, bool force = false);
        
        // 获取配置基类内容
        static ConfigVarBase::ptr LookupBase(const std::string& name);

        // 遍历输出配置模块里面所有配置项
        static void Visit(std::function<void(ConfigVarBase::ptr)> cb);

        // static void printMap(){
        //     std::cout << "Map begin " << std::endl;
        //     for(auto& m:GetDatas()){
        //         std::cout << m.first << " : " << m.second->getName() << " : " << std::dynamic_pointer_cast<ConfigVar<int>>(m.second)->toString()<< std::endl;
        //     }
        //     std::cout << "Map end " << std::endl;
        // }
private:
    // 返回所有的配置项
    static ConfigVarMap &GetDatas(){
        static ConfigVarMap s_datas;
        return s_datas;
    }

    // 配置项的RWMutex
    static RWMutexType &GetMutex() {
        static RWMutexType s_mutex;
        return s_mutex;
    }

};



