#include "config.h"
#include "env.h"
#include "util.h"

#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>

// // root 日志器
static Logger::ptr g_logger = SYLAR_LOG_ROOT();

// 获取配置基类内容
ConfigVarBase::ptr Config::LookupBase(const std::string& name){
    RWMutexType::ReadLock lock(GetMutex());
    // printMap();
    auto it = GetDatas().find(name);
    return it != GetDatas().end() ? it->second : nullptr;
}

// 加载配置成员内容node
static void ListAllMember(const std::string& prefix, const YAML::Node& node,
    std::list<std::pair<std::string, const YAML::Node>>& output){
    if(prefix.find_first_not_of("abcdefghikjlmnopqrstuvwxyz._012345678") != std::string::npos){
        SYLAR_LOG_ERROR(g_logger) << "Config invalid name: " << prefix << " : " << node;
        return;
    }

    // 将结构化有层级的yaml内容，拍平成 list，便于查询
    output.push_back(std::make_pair(prefix, node));
    if(node.IsMap()){
        for(auto it = node.begin(); it != node.end(); it++){
            ListAllMember(prefix.empty() ? it->first.Scalar() : prefix + "." + it->first.Scalar()
            , it->second, output);
        }
    }
}

// 加载Yaml文件内配置(覆盖默认配置) -- root 文件位置
void Config::LoadFromYaml(const YAML::Node &root){
    std::list<std::pair<std::string, const YAML::Node>> all_nodes;
    ListAllMember("", root, all_nodes);

    for(auto &it : all_nodes){
        // 根据每个key存入配置信息
        std::string key = it.first;
        // std::cout << key << '\t';
        if(key.empty()){
            continue;
        }

        std::transform(key.begin(), key.end(), key.begin(), ::tolower);
        ConfigVarBase::ptr var = LookupBase(key);
      
        if(var){
            // std::cout << "-->" << '\t'<< std::endl;
            // 有数据
            if(it.second.IsScalar()){   //  是否为字符串
                // 保存配置数据
                var->fromString(it.second.Scalar()); // 转为Scalar类型
                // std::cout << " var : " << it.second.Scalar() << std::endl;
            }else{
                std::stringstream ss;
                ss << it.second;        // 转换为string
                var->fromString(ss.str());
                // std::cout << " var : " << ss.str() << std::endl;
            }

        }
    }
}

// 记录每个文件的修改时间
static std::map<std::string, uint64_t> s_file2modifytime;
// 是否强制加载配置文件，非强制加载的情况下，如果记录的文件修改时间未变化，则跳过该文件的加载
// static Mutex s_mutex;

// 加载path文件夹里面的配置文件
void Config::LoadFromConfDir(const std::string& path, bool force){
    std::string absolute_path =  EnvMgr::GetInstance()->getAbsolutePath(path);
    std::vector<std::string> files;
    FSUtil::ListAllFile(files, absolute_path, ".yml");   // 遍历所有yml文件
    
    for(auto &i : files){
        SYLAR_LOG_INFO(g_logger) << "loading file: " << i;
        {
            struct stat st;
            // 获取指定路径的文件或文件系统对象的详细信息
            lstat(i.c_str(), &st); 
            RWMutexType::ReadLock lock(GetMutex());
            if(!force && s_file2modifytime[i] == (uint64_t)st.st_mtime){
                continue;
            }
            s_file2modifytime[i] = st.st_mtime;
        }
        try{
            // 加载每个文件内容
            YAML::Node root = YAML::LoadFile(i);
            LoadFromYaml(root);
            SYLAR_LOG_INFO(g_logger) << "LoadConfFile file=" << i << " ok";
        }catch(...){
            SYLAR_LOG_ERROR(g_logger) << "LoadConfFile file=" << i << " failed";
        }
    }
}

// 遍历回调配置模块里面所有配置项
void Config::Visit(std::function<void(ConfigVarBase::ptr)> cb){
    RWMutexType::ReadLock lock(GetMutex());
    ConfigVarMap &m = GetDatas();
    for(auto it = m.begin(); it != m.end(); it++){
        cb(it->second);
    }
}