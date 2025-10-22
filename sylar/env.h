#pragma once

/*
    环境变量配置模块
        提供程序运行时的环境变量管理功能
        使用key-value保存环境变量内容
*/

#include <vector>
#include <map>

#include "singleton.h"
#include "mutex.h"

class Env{
public:
    typedef RWMutex RWMutexType;
    // 初始化，包括记录程序名称与路径，解析命令行选项和参数
    bool init(int argc, char **argv);

    // 添加自定义环境变量，存储在程序内部的map结构中
    void add(const std::string &key, const std::string &val);

    // 获取是否存在键值为key的自定义环境变量
    bool has(const std::string &key);

    // 删除键值为key的自定义环境变量
    void del(const std::string &key);

    // 获键值为key的自定义环境变量，如果未找到，则返回提供的默认值
    std::string get(const std::string &key, const std::string &default_value = "");

    // 增加命令行帮助选项
    void addHelp(const std::string &key, const std::string &desc);

    // 删除命令行帮助选项
    void removeHelp(const std::string &key);

    // 打印帮助信息
    void printHelp();

    // 获取exe完整路径，从/proc/$pid/exe的软链接路径中获取，参考readlink(2)
    const std::string &getExe() const { return m_exe; }

    // 获取当前路径，从main函数的argv[0]中获取，以/结尾
    const std::string &getCwd() const { return m_cwd; }

    // 设置系统环境变量，参考setenv(3)
    bool setEnv(const std::string &key, const std::string &val);

    // 获取系统环境变量，参考getenv(3)
    std::string getEnv(const std::string &key, const std::string &default_value = "");

    // 提供一个相对当前的路径path，返回这个path的绝对路径
    std::string getAbsolutePath(const std::string &path) const;

    // 获取工作路径下path的绝对路径
    std::string getAbsoluteWorkPath(const std::string& path) const;

    // 获取配置文件路径，配置文件路径通过命令行-c选项指定，默认为当前目录下的conf文件夹
    std::string getConfigPath();

private:
    // Mutex
    RWMutexType m_mutex;
    // 存储程序的自定义环境变量
    std::map<std::string, std::string> m_args;
    // 存储帮助选项与描述
    std::vector<std::pair<std::string, std::string>> m_helps;

    // 程序名，也就是argv[0]
    std::string m_program;
    // 程序完整路径名，也就是/proc/$pid/exe软链接指定的路径 
    std::string m_exe;
    // 当前路径，从argv[0]中获取
    std::string m_cwd;

};

typedef Singleton<Env> EnvMgr;
