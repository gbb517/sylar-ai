#include "env.h"
#include "log.h"
#include "config.h"
#include <cstring>
#include <iomanip>

// 创建系统logger
static Logger::ptr env_g_logger = SYLAR_LOG_NAME("system");

// 初始化，包括记录程序名称与路径，解析命令行选项和参数
bool Env::init(int argc, char **argv){
    char link[1024] = {0};
    char path[1024] = {0};
    sprintf(link, "/proc/%d/exe", getpid());    //获取当前进程的可执行文件绝对路径
    readlink(link, path, sizeof(path));         //将目标路径存入path缓冲区
    // /path/xxx/exe
    m_exe = path;
    auto pos = m_exe.find_last_of('/');
    m_cwd = m_exe.substr(0, pos) + "/";

    m_program = argv[0];
    // 剩下的是参数内容
    // -config /path/to/config -file xxxx -d
    const char *now_key = nullptr;
    for(int i = 1; i < argc; i++){      // i=0是程序文件
        if(argv[i][0] == '-'){
            // 输入配置符号
            if(strlen(argv[i]) > 1){
                if(now_key){
                    // 如果key不为空，存入空，说明是上一次的key是没有参数的 -d
                    add(now_key, "");
                }
                now_key = argv[i] + 1;
            } else {
                SYLAR_LOG_ERROR(env_g_logger) << "invalid arg idx=" << i << " val=" << argv[i];
                return false;
            }

        }else {
            // 对应value
            if(now_key){
                // key - value
                add(now_key, argv[i]);
                now_key = nullptr;      // 清空
            }else{
                SYLAR_LOG_ERROR(env_g_logger) << "invalid arg idx=" << i << " val=" << argv[i];
                return false;
            }

        }
    }

    if(now_key){
        add(now_key, "");   // 最后一个key
    }
    return true;
}

// 添加自定义环境变量，存储在程序内部的map结构中
void Env::add(const std::string &key, const std::string &val){
    RWMutexType::WriteLock lock(m_mutex);
    m_args[key] = val;
}

// 获取是否存在键值为key的自定义环境变量
bool Env::has(const std::string &key){
    RWMutexType::ReadLock lock(m_mutex);
    // 存在返回true，反之false
    return (m_args.find(key) != m_args.end());
}

// 删除键值为key的自定义环境变量
void Env::del(const std::string &key){
    RWMutexType::WriteLock lock(m_mutex);
    m_args.erase(key);
}

// 获键值为key的自定义环境变量，如果未找到，则返回提供的默认值
std::string Env::get(const std::string &key, const std::string &default_value){
    RWMutexType::ReadLock lock(m_mutex);
    return m_args.find(key) != m_args.end() ?  m_args[key] : default_value;
}

// 增加命令行帮助选项
void Env::addHelp(const std::string &key, const std::string &desc){
    removeHelp(key); // 保证之前的key清除
    RWMutexType::WriteLock lock(m_mutex);
    m_helps.push_back(std::make_pair(key, desc));
}

// 删除命令行帮助选项
void Env::removeHelp(const std::string &key){
    RWMutexType::WriteLock lock(m_mutex);
    for(auto it = m_helps.begin(); it != m_helps.end();){
        if(it->first == key){
            it = m_helps.erase(it);
        }else{
            it++;
        }
    }
}

// 打印帮助信息
void Env::printHelp(){
    RWMutexType::ReadLock lock(m_mutex);
    std::cout << "Usage: " << m_program << " [options]" << std::endl;
    for(auto& h : m_helps){
        std::cout << std::setw(5) << "-" << h.first << " : " << h.second << std::endl;
    }
}

// 设置系统环境变量，参考setenv(3)
bool Env::setEnv(const std::string &key, const std::string &val){
    // 系统修改环境变量
    return !setenv(key.c_str(), val.c_str(), 1);
}

// 获取系统环境变量，参考getenv(3)
std::string Env::getEnv(const std::string &key, const std::string &default_value){
    const char *v = getenv(key.c_str());
    if(v == nullptr){
        return default_value;
    }
    return v;
}

// 提供一个相对当前的路径path，返回这个path的绝对路径
std::string Env::getAbsolutePath(const std::string &path) const{
    if(path.empty()){
        return "/";         // 根
    }
    if(path[0] == '/'){
        return path;        // 已经是绝对路径了
    }
    
    return m_cwd + path;
}

// 获取工作路径下path的绝对路径
std::string Env::getAbsoluteWorkPath(const std::string& path) const{
    if(path.empty()){
        return "/";         // 根
    }
    if(path[0] == '/'){
        return path;        // 已经是绝对路径了
    }

    static ConfigVar<std::string>::ptr g_server_work_path =
        Config::Lookup<std::string>("server.work_path");
    return g_server_work_path->getValue() + "/" + path;
}

std::string Env::getConfigPath() {
    return getAbsolutePath(get("c", "conf"));
}
