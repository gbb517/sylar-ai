/*
    常用辅助函数实现
*/

#include <unistd.h>
#include <string>
#include <time.h>
#include <dirent.h>
#include <signal.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <execinfo.h>
#include <cxxabi.h>
#include <algorithm>

#include "util.h"
#include "log.h"
#include "fiber.h"
#include <string.h>

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

pid_t GetThreadId() {
    return syscall(SYS_gettid);
}

uint64_t GetFiberId() {
    return Fiber::GetFiberId();
}

uint64_t GetElapsedMS(){
    struct timespec ts = {0};
    clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
    return ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

std::string GetThreadName(){
    char thread_name[16] = {0};
    pthread_getname_np(pthread_self(), thread_name, 16);
    return std::string(thread_name);
}

void SetThreadName(const std::string& name){
    pthread_setname_np(pthread_self(), name.substr(0, 15).c_str());
}

// 解析C++修饰符号名并将其转换为可读格式
static std::string demangle(const char *str){
    size_t size = 0;
    int status  = 0;
    std::string rt;
    rt.resize(256); // 预分配256字节的缓冲区
    // 提取符号核心部分​
    /*
        %*[^(]：跳过所有非(的字符（不存储）。
        %*[^_]：跳过所有非_的字符（不存储）。
        %255[^)+]：读取最多255个字符，直到遇到)或+（存储到rt中）。
    */
    if (1 == sscanf(str, "%*[^(]%*[^_]%255[^)+]", &rt[0])){
        // 将修饰名转换为可读格式
        char* v = abi::__cxa_demangle(&rt[0], nullptr, &size, &status);
        if(v){
            // 成功返回
            std::string result(v);
            free(v);
            return result;
        }
    }
    // 直接匹配字符串​--匹配任意非空白字符（最多255个）。
    if (1 == sscanf(str, "%255s", &rt[0])) {
        return rt;
    }

    return str;
}

// 将方法的堆栈调用以字符串数组的形式存放到vector中
//size是指想要看到的最大堆栈调用层级
//skip是为了简化不必要的前置调用堆栈用的，
void Backtrace(std::vector<std::string> &bt, int size, int skip){
    void** array = (void**)malloc((sizeof(void*) * size));
    size_t s = ::backtrace(array, size);

    char** strings = backtrace_symbols(array, s);
    if(strings == NULL) {
        SYLAR_LOG_ERROR(g_logger) << "backtrace_synbols error";
        return;
    }

    for(size_t i = skip; i < s; ++i) {
        bt.push_back(strings[i]);
    }

    //注意这里需要释放内存
    free(strings);
    free(array);

}

// 此方法目的是将存储的堆栈调用信息以字符串的形式返回出去
std::string BacktraceToString(int size, int skip, const std::string &prefix){
    std::vector<std::string> bt;
    Backtrace(bt, size, skip);
    std::stringstream ss;
    for(size_t i = 0; i < bt.size(); i++){
        ss << prefix << bt[i] << std::endl;
    }

    return ss.str();
}

uint64_t GetCurrentMS(){
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000ul + tv.tv_usec / 1000;
}

uint64_t GetCurrentUS(){
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000ul * 1000 + tv.tv_usec ;
}

std::string ToUpper(const std::string &name){
    std::string rt = name;
    std::transform(rt.begin(), rt.end(), rt.begin(), ::toupper);
    return rt;
}

std::string ToLower(const std::string &name){
    std::string rt = name;
    std::transform(rt.begin(), rt.end(), rt.begin(), ::tolower);
    return rt;
}

std::string Time2Str(time_t ts, const std::string &format){
    struct tm tm;
    // 时间戳（time_t）​​ 转换为本地时间的 ​​struct tm​​ 结构体
    localtime_r(&ts, &tm);
    char buf[64];
    strftime(buf, sizeof(buf), format.c_str(), &tm);
    return buf;
}

time_t Str2Time(const char *str, const char *format){
    struct tm t;
    memset(&t, 0, sizeof(t));
    if(!strptime(str, format, &t)){
        // 转换失败
        return 0;
    }
    // 本地时间（struct tm）​​ 转换为 ​​时间戳（time_t）
    return mktime(&t);
}

void FSUtil::ListAllFile(std::vector<std::string> &files, const std::string &path, const std::string &subfix){
    if(access(path.c_str(), 0) != 0){
        // 路径为空
        return;
    }
    DIR *dir = opendir(path.c_str());
    if(dir == nullptr){
        // 文件为空
        return;
    }
    struct dirent *dp = nullptr;
    while((dp = readdir(dir)) != nullptr){
        if(dp->d_type == DT_DIR){
            // 文件夹类型
            if(!strcmp(dp->d_name, ".") || !strcmp(dp->d_name, "..")){
                continue;
            }
            // 检索下一级文件夹
            ListAllFile(files, path + "/" + dp->d_name, subfix);    
        } else if(dp->d_type == DT_REG){
            // 普通文件​类型
            std::string filename(dp->d_name);
            if(subfix.empty()){
                // 后缀名为空
                files.push_back(path + "/" + filename);
            } else {
                if(filename.size() < subfix.size()){
                    // 文件名长度 比 后缀名还小 说明不是这个文件
                    continue;
                }
                if(filename.substr(filename.length() - subfix.size()) == subfix){
                    // 提取filename后缀名长度的子串
                    files.push_back(path + "/" + filename);
                }
            }
        }
    }
    closedir(dir);
}

static int __lstat(const char *file, struct stat *st = nullptr){
    struct stat lst;
    // 获取文件信息
    int ret = lstat(file, &lst);
    if(st){ 
        // st为空，只判断是否存在不获取信息
        *st = lst;
    }
    // 存在返回0，否则-1
    return ret;
}

static int __mkdir(const char *dirname){
    if(access(dirname, F_OK) == 0){
        return 0;
    }
    return mkdir(dirname, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH);
}

bool FSUtil::Mkdir(const std::string &dirname){
    if(__lstat(dirname.c_str()) == 0){
        return true;        // 存在文件
    }
    char *path = strdup(dirname.c_str());   // 动态复制字符串-->新指针
    // path + 1 开始跳过根目录 (/home/user)
    char *ptr = strchr(path + 1, '/');      // 查找特定字符的首次出现位置
    do{     // 只做一次
        // 循环处理每一级目录
        for(; ptr; *ptr = '/', ptr = strchr(ptr + 1, '/')){     // 迭代下一个'/'的位置
            *ptr = '\0';        // 临时截断
            if(__mkdir(path) != 0){     // 创建当前层级目录
                break;
            }
        }
        // 处理最后一级目录
        if(ptr != nullptr){
            break;  // 中途失败
        } else if(__mkdir(path) != 0){
            break;  // 最后一级失败
        }
        free(path);
        return true;
    } while(0);
    free(path);
    return false;
}

bool FSUtil::IsRunningPidfile(const std::string& pidfile){
    if(__lstat(pidfile.c_str()) != 0){
        return false;       // 不存在
    }
    std::ifstream ifs(pidfile);
    std::string line;
    if(!ifs || !std::getline(ifs, line)){
        return false;   // 文件打开失败
    }
    if(line.empty()){
        return false;   // 文件为空
    }
    pid_t pid = atoi(line.c_str());
    if(pid <= 1){
        return false;   // PID 必须大于 1（1 通常是 init 进程），<= 1为系统进程防止误删
    }
    if(kill(pid, 0) != 0){
        return false;   // 进程不存在或无权限发送信号
    }
    return true;
}

bool FSUtil::Unlink(const std::string &filename, bool exist){
    if(!exist && __lstat(filename.c_str())){
        return true;    // 不存在
    }
    return ::unlink(filename.c_str()) == 0;
}

bool FSUtil::Rm(const std::string& path){
    struct stat st;
    if(lstat(path.c_str(), &st)){
        return true;    // 不存在
    }
    if(!(st.st_mode & S_IFDIR)){
        return Unlink(path);    // 不是目录，文件直接删除
    }
    DIR *dir = opendir(path.c_str());
    if(!dir){
        return false;
    }

    bool ret = true;
    struct dirent *dp = nullptr;
    // 遍历删除目录下文件
    while((dp == readdir(dir))){
        if(!strcmp(dp->d_name, ".") || !strcmp(dp->d_name, "..")){      // 存在 .文件和..文件，不做处理
            continue;   // 遇到 . 或 .. continue; 进入下一个dp的name
        }
        // 遍历当前目录下的所有文件并删除
        std::string dirname = path + "/" + dp->d_name;
        ret = Rm(dirname);
    }
    closedir(dir);
    if(::rmdir(path.c_str())){
        ret = false;
    }
    return ret;
}

bool FSUtil::Mv(const std::string& from, const std::string& to){
    if(!Rm(to)){
        // to中的同名文件无法删除，报错
        return false;
    }
    // 原子移动文件/目录(同一文件系统)
    return rename(from.c_str(), to.c_str()) == 0;
}

bool FSUtil::Realpath(const std::string &path, std::string &rpath){
    if(__lstat(path.c_str())){
        return false;
    }
    char *ptr = ::realpath(path.c_str(), nullptr);
    if(nullptr == ptr){
        return false;
    }
    std::string(ptr).swap(rpath);
    free(ptr);
    return true;
}

bool FSUtil::Symlink(const std::string &from, const std::string &to){
    if(!Rm(to)){
        return false;
    }
    return ::symlink(from.c_str(), to.c_str()) == 0;
}

std::string FSUtil::Dirname(const std::string &filename){
    // 返回文件的所在目录名
    if(filename.empty()){
        return ".";
    } 
    auto pos = filename.rfind('/');
    if(pos == 0){
        return "/";     // 当前目录
    } else if(pos == std::string::npos){
        return ".";     // 无 '/'
    } else {
        return filename.substr(0, pos);
    }
}

std::string FSUtil::Basename(const std::string &filename){
    // 返回单独文件名
    if(filename.empty()){
        return filename;
    }
    auto pos = filename.rfind('/');
    if(pos == std::string::npos){
        return filename;      // 本身
    } else {
        return filename.substr(pos + 1);
    }
}

bool FSUtil::OpenForRead(std::ifstream &ifs, const std::string &filename, std::ios_base::openmode mode){
    ifs.open(filename.c_str(), mode);
    return ifs.is_open();
}

bool FSUtil::OpenForWrite(std::ofstream &ofs, const std::string &filename, std::ios_base::openmode mode){
    ofs.open(filename.c_str(), mode);
    if(!ofs.is_open()){
        std::string dir = Dirname(filename);
        Mkdir(dir);
        ofs.open(filename.c_str(), mode);
    }
    return ofs.is_open();
}

int8_t TypeUtil::ToChar(const std::string &str){
    if(str.empty()){
        return 0;
    }
    return *str.begin();
}

int64_t TypeUtil::Atoi(const std::string &str){
    if(str.empty()){
        return 0;
    }
    // 字符串转换为 ​​无符号长长整型, 10进制
    return strtoull(str.c_str(), nullptr, 10);
}

double TypeUtil::Atof(const std::string &str){
    if(str.empty()){
        return 0;
    }
    return atof(str.c_str());
}

int8_t TypeUtil::ToChar(const char *str){
    if(str == nullptr){
        return 0;
    }
    return str[0];
}

int64_t TypeUtil::Atoi(const char *str){
    if(str == nullptr){
        return 0;
    }
    return strtoull(str, nullptr, 10);
}

double TypeUtil::Atof(const char *str){
    if(str == nullptr){
        return 0;
    }
    return atof(str);
}

std::string StringUtil::Format(const char* fmt, ...){
    va_list ap;
    va_start(ap, fmt);
    auto v = Formatv(fmt, ap);
    va_end(ap);
    return v;
}

std::string StringUtil::Formatv(const char* fmt, va_list ap){
    char* buf = nullptr;
    auto len = vasprintf(&buf, fmt, ap);
    if(len == -1){
        return "";
    }
    std::string ret(buf, len);
    free(buf);
    return ret;
}

static const char uri_chars[256] = {
    /* 0 */
    0, 0, 0, 0, 0, 0, 0, 0,   0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,   0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,   0, 0, 0, 0, 0, 1, 1, 0,
    1, 1, 1, 1, 1, 1, 1, 1,   1, 1, 0, 0, 0, 1, 0, 0,
    /* 64 */
    0, 1, 1, 1, 1, 1, 1, 1,   1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1,   1, 1, 1, 0, 0, 0, 0, 1,
    0, 1, 1, 1, 1, 1, 1, 1,   1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1,   1, 1, 1, 0, 0, 0, 1, 0,
    /* 128 */
    0, 0, 0, 0, 0, 0, 0, 0,   0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,   0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,   0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,   0, 0, 0, 0, 0, 0, 0, 0,
    /* 192 */
    0, 0, 0, 0, 0, 0, 0, 0,   0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,   0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,   0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,   0, 0, 0, 0, 0, 0, 0, 0,
};

static const char xdigit_chars[256] = {
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,1,2,3,4,5,6,7,8,9,0,0,0,0,0,0,
    0,10,11,12,13,14,15,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,10,11,12,13,14,15,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
};

#define CHAR_IS_UNRESERVED(c)           \
    (uri_chars[(unsigned char)(c)])

//-.0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ_abcdefghijklmnopqrstuvwxyz~
std::string StringUtil::UrlEncode(const std::string& str, bool space_as_plus) {
    static const char *hexdigits = "0123456789ABCDEF";
    std::string* ss = nullptr;
    const char* end = str.c_str() + str.length();
    for(const char* c = str.c_str() ; c < end; ++c) {
        if(!CHAR_IS_UNRESERVED(*c)) {
            if(!ss) {
                ss = new std::string;
                ss->reserve(str.size() * 1.2);
                ss->append(str.c_str(), c - str.c_str());
            }
            if(*c == ' ' && space_as_plus) {
                ss->append(1, '+');
            } else {
                ss->append(1, '%');
                ss->append(1, hexdigits[(uint8_t)*c >> 4]);
                ss->append(1, hexdigits[*c & 0xf]);
            }
        } else if(ss) {
            ss->append(1, *c);
        }
    }
    if(!ss) {
        return str;
    } else {
        std::string rt = *ss;
        delete ss;
        return rt;
    }
}

std::string StringUtil::UrlDecode(const std::string& str, bool space_as_plus) {
    std::string* ss = nullptr;
    const char* end = str.c_str() + str.length();
    for(const char* c = str.c_str(); c < end; ++c) {
        if(*c == '+' && space_as_plus) {
            if(!ss) {
                ss = new std::string;
                ss->append(str.c_str(), c - str.c_str());
            }
            ss->append(1, ' ');
        } else if(*c == '%' && (c + 2) < end
                    && isxdigit(*(c + 1)) && isxdigit(*(c + 2))){
            if(!ss) {
                ss = new std::string;
                ss->append(str.c_str(), c - str.c_str());
            }
            ss->append(1, (char)(xdigit_chars[(int)*(c + 1)] << 4 | xdigit_chars[(int)*(c + 2)]));
            c += 2;
        } else if(ss) {
            ss->append(1, *c);
        }
    }
    if(!ss) {
        return str;
    } else {
        std::string rt = *ss;
        delete ss;
        return rt;
    }
}

std::string StringUtil::Trim(const std::string& str, const std::string& delimit) {
    // 找到分割符任意字符
    auto begin = str.find_first_not_of(delimit);
    if(begin == std::string::npos) {
        return "";
    }
    auto end = str.find_last_not_of(delimit);
    return str.substr(begin, end - begin + 1);
}

std::string StringUtil::TrimLeft(const std::string& str, const std::string& delimit) {
    auto begin = str.find_first_not_of(delimit);
    if(begin == std::string::npos) {
        return "";
    }
    return str.substr(begin);
}

std::string StringUtil::TrimRight(const std::string& str, const std::string& delimit) {
    auto end = str.find_last_not_of(delimit);
    if(end == std::string::npos) {
        return "";
    }
    return str.substr(0, end);
}

std::string StringUtil::WStringToString(const std::wstring& ws) {
    std::string str_locale = setlocale(LC_ALL, "");
    const wchar_t* wch_src = ws.c_str();
    size_t n_dest_size = wcstombs(NULL, wch_src, 0) + 1;
    char *ch_dest = new char[n_dest_size];
    memset(ch_dest,0,n_dest_size);
    wcstombs(ch_dest,wch_src,n_dest_size);
    std::string str_result = ch_dest;
    delete []ch_dest;
    setlocale(LC_ALL, str_locale.c_str());
    return str_result;
}

std::wstring StringUtil::StringToWString(const std::string& s) {
    std::string str_locale = setlocale(LC_ALL, "");
    const char* chSrc = s.c_str();
    size_t n_dest_size = mbstowcs(NULL, chSrc, 0) + 1;
    wchar_t* wch_dest = new wchar_t[n_dest_size];
    wmemset(wch_dest, 0, n_dest_size);
    mbstowcs(wch_dest,chSrc,n_dest_size);
    std::wstring wstr_result = wch_dest;
    delete []wch_dest;
    setlocale(LC_ALL, str_locale.c_str());
    return wstr_result;
}


