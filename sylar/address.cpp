#include "address.h"
#include "log.h"
#include "endian.h"

#include <sstream>
#include <netdb.h>
#include <ifaddrs.h>
#include <stddef.h>

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

template<typename T>
static T CreateMask(uint32_t bits){
    return (1 << (sizeof(T) * 8 - bits)) - 1;
}

template<typename T>
static uint32_t CountBytes(T value){
    uint32_t result = 0;    // 检查几位
    for(; value; ++result){
        // 每次去除最后一位
        value &= value - 1;
    }
    return result;
}

Address::ptr Address::LookupAny(const std::string host, int family, int type, int protocol){
    std::vector<Address::ptr> result;
    if(Lookup(result, host, family, type, protocol)){
        return result[0];
    }
    return nullptr;
}

std::shared_ptr<IPAddress> Address::LookupAnyIPAddress(const std::string &host, 
    int family, int type, int protocol){
    std::vector<Address::ptr> result;
    if(Lookup(result, host, family, type, protocol)){
        for(auto &i : result){
            IPAddress::ptr v = std::dynamic_pointer_cast<IPAddress>(i);
            // 返回任意有效IP地址
            if(v){
                return v;
            }
        }
    }
    return nullptr;
}

bool Address::Lookup(std::vector<Address::ptr> &result, const std::string host,
                     int family, int type, int protocol){
    addrinfo hints, *results, *next;
    hints.ai_flags = 0;
    hints.ai_family = family;
    hints.ai_socktype = type;
    hints.ai_protocol = protocol;
    hints.ai_addrlen = 0;
    hints.ai_canonname = NULL;
    hints.ai_addr = NULL;
    hints.ai_next = NULL;           
    
    std::string node;
    const char *service = NULL;

    // 检查 ipv6address serivce "[::1]:8080"
    if(!host.empty() && host[0] == '['){
        // memchr 搜索字符首次出现位置
        const char *endipv6 = (const char*)memchr(host.c_str() + 1, ']', host.size() - 1);
        if(endipv6){
            if(*(endipv6 + 1) == ':'){
                service = endipv6 + 2;   // 提取端口（如 `":8080"` 的 `8080`）
            }
            node = host.substr(1, endipv6 - host.c_str() - 1);
        }
    }

    // 检查node service 普通主机名或IPv4处理
    if(node.empty()){
        service = (const char*)memchr(host.c_str(), ':', host.size());
        if(service){
            // 没有第二个 ':'
            if(!memchr(service + 1, ':', host.c_str() + host.size() - service - 1)){
                node = host.substr(0, service - host.c_str()); // 提取主机名
                ++service; // 跳过 :
            }
        }
    }

    if(node.empty()){
        node = host;    // 无端口
    }
    // getaddrinfo 解析地址​返回addrinfo 链表到results
    int error = getaddrinfo(node.c_str(), service, &hints, &results);
    if(error){
        SYLAR_LOG_DEBUG(g_logger) << "Address::Lookup getaddress(" << host << ", "
                                  << family << ", " << type << ") err=" << error << " errstr="
                                  << gai_strerror(error);
        return false;
    }

    next = results;
    while(next){
        // 将results的节点创建到result返回
        result.push_back(Create(next->ai_addr, (socklen_t)next->ai_addrlen));
        // 一个ip/端口可以对应多种接字类型，比如SOCK_STREAM, SOCK_DGRAM, SOCK_RAW，所以这里会返回重复的结果
        SYLAR_LOG_DEBUG(g_logger) << "family:" << next->ai_family << ", sock type:" << next->ai_socktype;
        next = next->ai_next;
    }

    freeaddrinfo(results);
    return !result.empty();
}

bool Address::GetInterfaceAddresses(std::multimap<std::string, std::pair<Address::ptr, uint32_t>> &result,
                                    int family){
    // 获取系统中所有网络接口的地址信息（IPv4 和 IPv6）                             
    struct ifaddrs *next, *results;
    // 获取网络接口列表​
    if(getifaddrs(&results) != 0){
        // 失败
        SYLAR_LOG_DEBUG(g_logger) << "Address::GetInterfaceAddresses getifaddrs "
                                     " err="
                                  << errno << " errstr=" << strerror(errno);
        return false;
    }
    try{
        for(next = results; next; next = next->ifa_next){
            Address::ptr addr;
            uint32_t prefix_len = ~0u;
            if(family != AF_UNSPEC && family != next->ifa_addr->sa_family){
                // 如果 family 不是 AF_UNSPEC（任意），并且当前接口的地址族不匹配
                continue;
            }
            switch(next->ifa_addr->sa_family){
            case AF_INET:{
                addr = Create(next->ifa_addr, sizeof(sockaddr_in));
                uint32_t netmask = ((sockaddr_in *)next->ifa_netmask)->sin_addr.s_addr;
                prefix_len = CountBytes(netmask);   // 计算子网掩码位数 255.255.255.0 → 24
            } break;    
            case AF_INET6:{
                addr = Create(next->ifa_addr, sizeof(sockaddr_in6));
                in6_addr &netmask = ((sockaddr_in6 *)next->ifa_netmask)->sin6_addr;
                prefix_len = 0;
                for(int i = 0; i < 16; i++){
                    prefix_len += CountBytes(netmask.s6_addr[i]);    // 计算 IPv6 前缀长度 ffff:ffff:: → 64
                }
            } break;
            default:
                break;
            }
            
            if(addr){
                result.insert(std::make_pair(next->ifa_name, std::make_pair(addr, prefix_len)));
            }
        }
    }catch(...){
        // 捕获​​所有未被明确处理的异常​
        SYLAR_LOG_ERROR(g_logger) << "Address::GetInterfaceAddresses exception";
        freeifaddrs(results);   
        return false;
    }
    freeifaddrs(results);   // 释放 getifaddrs() 分配的内存
    return !result.empty();
}

bool Address::GetInterfaceAddresses(std::vector<std::pair<Address::ptr, uint32_t>> &result,
                                      const std::string &iface, int family){
    // 获取​​指定网络接口​​    iface：接口名称                                
    if(iface.empty() || iface == "*"){
        // 空或 "*" 表示所有接口
        if(family == AF_INET || family == AF_UNSPEC){
            result.push_back(std::make_pair(Address::ptr(new IPv4Address()), 0u));
        }
        if(family == AF_INET6 || family == AF_UNSPEC){
            result.push_back(std::make_pair(Address::ptr(new IPv6Address()), 0u));
        }
        return true;
    }               

    std::multimap<std::string, std::pair<Address::ptr, uint32_t>> results;
    if(!GetInterfaceAddresses(results, family)){
        // 没有address
        return false;
    }

    auto its = results.equal_range(iface);  // 查找所有键为 iface 的条目
    for(; its.first != its.second; ++its.first){
        // its.second指向下一个对象
        result.push_back(its.first->second);
    }

    return !result.empty();
} 

int Address::getFamily() const {
    return getAddr()->sa_family;
}

std::string Address::toString() const{
    std::stringstream ss;
    insert(ss);
    return ss.str();
}

Address::ptr Address::Create(const sockaddr *addr, socklen_t addrlen){
    if(addr == nullptr){
        return nullptr;
    }

    Address::ptr result;
    switch(addr->sa_family){
    case AF_INET:
        result.reset(new IPv4Address(*(const sockaddr_in *)addr));
        break;
    case AF_INET6:
        result.reset(new IPv6Address(*(const sockaddr_in6 *)addr));
        break;
    default:
        result.reset(new UnknownAddress(*addr));
        break;
    }
    return result;
}

bool Address::operator<(const Address &rhs) const{
    socklen_t minlen = std::min(getAddrLen(), rhs.getAddrLen());
    // 先比addr，再比长度
    int result = memcmp(getAddr(), rhs.getAddr(), minlen);
    if(result < 0){
        return true;
    } else if(result > 0){
        return false;
    } else if(getAddrLen() < rhs.getAddrLen()){
        return true;
    }
    return false;
}

bool Address::operator==(const Address &rhs) const {
    return getAddrLen() == rhs.getAddrLen() && memcmp(getAddr(), rhs.getAddr(), getAddrLen()) == 0;
}

bool Address::operator!=(const Address &rhs) const {
    return !(*this == rhs);
}

IPAddress::ptr IPAddress::Create(const char *address, uint16_t port){
    addrinfo hints, *results;
    memset(&hints, 0, sizeof(hints));

    hints.ai_flags = AI_NUMERICHOST;    // 要求地址必须是数字格式 "127.0.0.1"
    hints.ai_family = AF_UNSPEC;        // IPv4 或 IPv6 地址

    int error = getaddrinfo(address, NULL, &hints, &results);
    if(error){
        SYLAR_LOG_DEBUG(g_logger) << "IPAddress::Create(" << address
                                  << ", " << port << ") error=" << error
                                  << " errno=" << errno << " errstr=" << strerror(errno);
        return nullptr;
    }
    try{
        IPAddress::ptr result = std::dynamic_pointer_cast<IPAddress>(
            Address::Create(results->ai_addr, (socklen_t)results->ai_addrlen));
        if(result){
            result->setPort(port);
        }
        freeaddrinfo(results);
        return result;
    } catch(...) {
        freeaddrinfo(results);
        return nullptr;
    }  
}

IPv4Address::ptr IPv4Address::Create(const char *address, uint16_t port){
    IPv4Address::ptr rt(new IPv4Address);
    rt->m_addr.sin_port = byteswapOnLittleEndian(port); // 大端序存储
    int result = inet_pton(AF_INET, address, &rt->m_addr.sin_addr); // IPv4 地址转换为二进制格式
    if(result <= 0){
        SYLAR_LOG_DEBUG(g_logger) << "IPv4Address::Create(" << address << ", "
                                  << port << ") rt=" << result << " errno=" << errno
                                  << " errstr=" << strerror(errno);
        return nullptr;
    }
    return rt;
}

IPv4Address::IPv4Address(const sockaddr_in &address){
    m_addr = address;
}

IPv4Address::IPv4Address(uint32_t address, uint16_t port){
    memset(&m_addr, 0, sizeof(m_addr));
    m_addr.sin_family = AF_INET;
    m_addr.sin_port = byteswapOnLittleEndian(port);
    m_addr.sin_addr.s_addr = byteswapOnLittleEndian(address);
}

sockaddr *IPv4Address::getAddr() {
    return (sockaddr *)&m_addr;
}

const sockaddr *IPv4Address::getAddr() const {
    return (sockaddr *)&m_addr;
}

socklen_t IPv4Address::getAddrLen() const {
    return sizeof(m_addr);
}

std::ostream &IPv4Address::insert(std::ostream &os) const{
    uint32_t addr = byteswapOnLittleEndian(m_addr.sin_addr.s_addr);
    os << ((addr >> 24) & 0xff) << "."
       << ((addr >> 16) & 0xff) << "."
       << ((addr >> 8) & 0xff) << "."
       << ((addr & 0xff));
    os << ":" << byteswapOnLittleEndian(m_addr.sin_port);
    return os;
}

IPAddress::ptr IPv4Address::broadcastAddress(uint32_t prefix_len){
    if(prefix_len > 32){
        return nullptr;
    }

    sockaddr_in baddr(m_addr);
    baddr.sin_addr.s_addr |= byteswapOnLittleEndian(    // |= 将掩码应用到地址的低位得到广播地址
        CreateMask<uint32_t>(prefix_len));  // 低 32 - prefix_len 位为 1 的掩码
    return IPv4Address::ptr(new IPv4Address(baddr));
}

IPAddress::ptr IPv4Address::networkAddress(uint32_t prefix_len){
    if(prefix_len > 32){
        return nullptr;
    }
    
    sockaddr_in baddr(m_addr);
    baddr.sin_addr.s_addr &= byteswapOnLittleEndian(~CreateMask<uint32_t>(prefix_len));
    return IPv4Address::ptr(new IPv4Address(baddr));
}

IPAddress::ptr IPv4Address::subnetMask(uint32_t prefix_len){
    sockaddr_in subnet;
    memset(&subnet, 0, sizeof(subnet));
    subnet.sin_family = AF_INET;
    subnet.sin_addr.s_addr = ~byteswapOnLittleEndian(CreateMask<uint32_t>(prefix_len));
    return IPv4Address::ptr(new IPv4Address(subnet));
}

uint32_t IPv4Address::getPort() const {
    return byteswapOnLittleEndian(m_addr.sin_port);
}

void IPv4Address::setPort(uint16_t v) {
    m_addr.sin_port = byteswapOnLittleEndian(v);
}

IPv6Address::ptr IPv6Address::Create(const char *address, uint16_t port){
    IPv6Address::ptr rt(new IPv6Address);
    // 网络字节序转为本地字节序
    rt->m_addr.sin6_port = byteswapOnLittleEndian(port);
    int result = inet_pton(AF_INET6, address, &rt->m_addr.sin6_addr);
    if(result <= 0){
        SYLAR_LOG_DEBUG(g_logger) << "IPv6Address::Create(" << address << ", "
                                  << port << ") rt=" << result << " errno=" << errno
                                  << " errstr=" << strerror(errno);
        return nullptr;
    }
    return rt;
}
    
IPv6Address::IPv6Address(){
    memset(&m_addr, 0, sizeof(m_addr));
    m_addr.sin6_family = AF_INET6;
}

IPv6Address::IPv6Address(const sockaddr_in6 &address){
    m_addr = address;
}

IPv6Address::IPv6Address(const uint8_t address[16], uint16_t port){
    memset(&m_addr, 0, sizeof(m_addr));
    m_addr.sin6_family = AF_INET6;
    m_addr.sin6_port = byteswapOnLittleEndian(port);
    // m_addr.sin6_addr.s6_addr 地址缓冲区
    memcpy(&m_addr.sin6_addr.s6_addr, address, 16);
}

const sockaddr *IPv6Address::getAddr() const{
    return (sockaddr*)&m_addr;
}

sockaddr *IPv6Address::getAddr() {
    return (sockaddr*)&m_addr;
}

socklen_t IPv6Address::getAddrLen() const{
    return sizeof(m_addr);
}

std::ostream &IPv6Address::insert(std::ostream &os) const{
    // 2001:0db8:0000:0000:0000:ff00:0042:8329 + 443
    os << "[";
    uint16_t *addr = (uint16_t*)m_addr.sin6_addr.s6_addr; // 将128位地址视为8个16位组(4个数)
    bool used_zeros = false;    // 标记是否已压缩连续的0
    for(size_t i = 0; i < 8; i++){
        // 处理每个16位组
        if(addr[i] == 0 && !used_zeros){
            continue;
        }
        if(i && addr[i-1] == 0 && !used_zeros){
            os << ":";  // 遇到连续0的结束位置
            used_zeros = true;
        }
        if(i){
            os << ":";  // 组间用 `:` 分隔
        }
        os << std::hex << (int)byteswapOnLittleEndian(addr[i]) << std::dec;
    }

    if(!used_zeros && addr[7] == 0){
        os << "::";
    }
    os << "]:" << byteswapOnLittleEndian(m_addr.sin6_port);
    // [2001:db8::ff00:42:8329]:443
    return os;
}

IPAddress::ptr IPv6Address::broadcastAddress(uint32_t prefix_len){
    sockaddr_in6 baddr(m_addr);
    // 找到 prefix_len 所在的字节位置
    baddr.sin6_addr.s6_addr[prefix_len / 8] |= CreateMask<uint8_t>(prefix_len % 8); 
    // 剩余位（prefix_len % 8）上应用掩码 1 
    for(int i = prefix_len / 8 + 1; i < 16; i++){
        baddr.sin6_addr.s6_addr[i] = 0xff;
    }
    return IPv6Address::ptr(new IPv6Address(baddr));
}

IPAddress::ptr IPv6Address::networkAddress(uint32_t prefix_len){
    // 子网的最小地址
    sockaddr_in6 baddr(m_addr);
    baddr.sin6_addr.s6_addr[prefix_len / 8] &= CreateMask<uint8_t>(prefix_len % 8);
    for (int i = prefix_len / 8 + 1; i < 16; ++i) {
        baddr.sin6_addr.s6_addr[i] = 0x00;
    }
    return IPv6Address::ptr(new IPv6Address(baddr));
}

IPAddress::ptr IPv6Address::subnetMask(uint32_t prefix_len){
    sockaddr_in6 subnet;
    memset(&subnet, 0, sizeof(subnet));
    subnet.sin6_family = AF_INET6;
    subnet.sin6_addr.s6_addr[prefix_len / 8] = ~CreateMask<uint8_t>(prefix_len % 8);
    for(uint32_t i = 0; i < prefix_len / 8; i++){
        subnet.sin6_addr.s6_addr[i] = 0xff; // 前 prefix_len / 8 字节全部置 1
    }
    // ffff:ffff:ffff:ffff::
    return IPv6Address::ptr(new IPv6Address(subnet));
}

uint32_t IPv6Address::getPort() const {
    return byteswapOnLittleEndian(m_addr.sin6_port);
}

void IPv6Address::setPort(uint16_t v) {
    m_addr.sin6_port = byteswapOnLittleEndian(v);
}
// 获取sun_path的最大长度
static const size_t MAX_PATH_LEN = sizeof(((sockaddr_un *)0)->sun_path) - 1;

UnixAddress::UnixAddress(){
    memset(&m_addr, 0, sizeof(m_addr));
    m_addr.sun_family = AF_UNIX;
    // offsetof 计算 sun_path 在 sockaddr_un 结构体中的偏移量, 通常是2字节，因为前面有 sun_family
    m_length = offsetof(sockaddr_un, sun_path) + MAX_PATH_LEN;
    // 总长度是 结构体基础偏移 + 路径最大长度
}

UnixAddress::UnixAddress(const std::string &path){
    memset(&m_addr, 0, sizeof(m_addr));
    m_addr.sun_family = AF_UNIX;
    m_length = path.size() + 1;     // 字符串 + '\0'
    
    if(!path.empty() && path[0] == '\0'){
        // path 是空字符
        --m_length;
    }

    if(m_length > sizeof(m_addr.sun_path)){
        throw std::logic_error("path too long");
    }
    memcpy(m_addr.sun_path, path.c_str(), m_length);
    m_length += offsetof(sockaddr_un, sun_path);
}

const sockaddr *UnixAddress::getAddr() const{
    return (sockaddr *)&m_addr;
}

sockaddr *UnixAddress::getAddr(){
    return (sockaddr *)&m_addr;
}

socklen_t UnixAddress::getAddrLen() const{
    return m_length;
}

void UnixAddress::setAddrLen(uint32_t v){
    m_length = v;
}

std::string UnixAddress::getPath() const{
    std::stringstream ss;
    // 抽象命名空间路径​
    if(m_length > offsetof(sockaddr_un, sun_path) && m_addr.sun_path[0] == '\0'){
        // ​​m_addr.sun_path + 1 跳过首字符 \0
        // m_length - offsetof(...) - 1  减去结构体头部和首字符 \0
        ss << "\\0" << std::string(m_addr.sun_path + 1, m_length - offsetof(sockaddr_un, sun_path) - 1);
    } else {
        ss << m_addr.sun_path;
    }
    return ss.str();
}

std::ostream &UnixAddress::insert(std::ostream &os) const{
    if(m_length > offsetof(sockaddr_un, sun_path) && m_addr.sun_path[0] == '\0'){
        return os << "\\0" << std::string(m_addr.sun_path + 1, m_length - offsetof(sockaddr_un, sun_path) - 1);
    }
    return os << m_addr.sun_path;
}

UnknownAddress::UnknownAddress(int family){
    memset(&m_addr, 0, sizeof(m_addr));
    m_addr.sa_family = family;
}

UnknownAddress::UnknownAddress(const sockaddr &addr){
    m_addr = addr;
}

sockaddr *UnknownAddress::getAddr() {
    return (sockaddr *)&m_addr;
}

const sockaddr *UnknownAddress::getAddr() const {
    return &m_addr;
}

socklen_t UnknownAddress::getAddrLen() const {
    return sizeof(m_addr);
}

std::ostream &UnknownAddress::insert(std::ostream &os) const {
    os << "[UnknownAddress family=" << m_addr.sa_family << "]";
    return os;
}

std::ostream &operator<<(std::ostream &os, const Address &addr){
    return addr.insert(os);
}