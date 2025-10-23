#include "http.h"
#include "sylar/util.h"

namespace http{

HttpMethod StringToHttpMethod(const std::string& m){
#define XX(num, name, string)                   \
    if(strcmp(#string, m.c_str()) == 0) {       \
        return HttpMethod::name;                \
    }   
    HTTP_METHOD_MAP(XX);
#undef XX
    return HttpMethod::INVALID_METHOD;
}

HttpMethod CharsToHttpMethod(const char *m){
#define XX(num, name, string)                   \
    if(strncmp(#string, m, strlen(#string)) == 0){  \
        return HttpMethod::name;                    \
    }
    HTTP_METHOD_MAP(XX);
#undef XX
    return HttpMethod::INVALID_METHOD;
}

static const char *s_method_string[] = {
#define XX(num, name, string) #string,
    HTTP_METHOD_MAP(XX)
#undef XX
};

const char* HttpMethodToString(const HttpMethod &m){
    uint32_t idx = (uint32_t)m;
    if(idx >= (sizeof(s_method_string) / sizeof(s_method_string[0]))){  // 越界
        return "<unknown>";
    }
    return s_method_string[idx];
}

const char* HttpStatusToString(const HttpStatus &s){
    switch(s){
#define XX(code, name, msg) \
    case HttpStatus::name:  \
        return #msg;
        HTTP_STATUS_MAP(XX);
#undef XX
    default:
        return "<unknown>";
    }
}

bool CaseInsensitiveLess::operator()(const std::string& lhs, const std::string& rhs) const{
    // 忽略大小写比较
    return strcasecmp(lhs.c_str(), rhs.c_str()) < 0;
}

HttpRequest::HttpRequest(uint8_t version, bool close)
    : m_methods(HttpMethod::GET)
    , m_version(version)
    , m_close(close)
    , m_websocket(false)
    , m_parserParamFlag(0)
    , m_path("/"){ 
}

std::string HttpRequest::getHeader(const std::string& key, const std::string& def) const{
    auto it = m_headers.find(key);
    return it == m_headers.end() ? def : it->second;
}

std::shared_ptr<HttpResponse> HttpRequest::createResponse(){
    HttpResponse::ptr rsp(new HttpResponse(getVersion(), isClose()));
    return rsp;
}

std::string HttpRequest::getParam(const std::string& key, const std::string& def){
    initQueryParam();
    initBodyParam();
    auto it = m_params.find(key);
    return it == m_params.end() ? def : it->second;
}

std::string HttpRequest::getCookie(const std::string& key, const std::string& def){
    initCookies();
    auto it = m_cookies.find(key);
    return it == m_cookies.end() ? def : it->second;
}

bool HttpRequest::hasHeader(const std::string& key, std::string* val){
    auto it = m_headers.find(key);
    if(it == m_headers.end()){
        return false;
    }
    if(val){        // 判断是否有接收值
        *val = it->second;
    }
    return true;
}

bool HttpRequest::hasParam(const std::string& key, std::string* val){
    initQueryParam();
    initBodyParam();
    auto it = m_params.find(key);
    if(it == m_params.end()){
        return false;
    }
    if(val){        // 判断是否有接收值
        *val = it->second;
    }
    return true;
}

bool HttpRequest::hasCookie(const std::string& key, std::string* val){
    initCookies();
    auto it = m_cookies.find(key);
    if(it == m_cookies.end()){
        return false;
    }
    if(val){        // 判断是否有接收值
        *val = it->second;
    }
    return true;
}

std::ostream& HttpRequest::dump(std::ostream& os) const{
    //GET /uri HTTP/1.1
    //Host: wwww.sylar.top
    //
    //
    os << HttpMethodToString(m_methods) << " "
       << m_path
       << (m_query.empty() ? "" : "?")
       << m_query
       << (m_fragment.empty() ? "" : "#")
       << m_fragment
       << " HTTP/"
       << ((uint32_t)(m_version >> 4))
       << "."
       << ((uint32_t)(m_version & 0x0F))
       << "\r\n";
    if (!m_websocket) {
        os << "Connection: " << (m_close ? "close" : "keep-alive") << "\r\n";
    }
    for (auto &i : m_headers) {
        if (!m_websocket && strcasecmp(i.first.c_str(), "Connection") == 0) {
            continue;
        }
        if(!m_body.empty() && strcasecmp(i.first.c_str(), "Content-Length") == 0) {
            continue;
        }
        os << i.first << ": " << i.second << "\r\n";
    }

    if (!m_body.empty()) {
        os << "Content-Length: " << m_body.size() << "\r\n\r\n"
           << m_body;
    } else {
        os << "\r\n";
    }
    return os;
}

std::string HttpRequest::toString() const{
    std::stringstream ss;
    dump(ss);
    return ss.str();
}

void HttpRequest::initQueryParam(){
    // 解析 HTTP 请求中的查询参数（即 URL 中 flag 后面的部分）(name=John&age=20)
    // 已解析url参数
    if(m_parserParamFlag & 0x1){
        return;
    }
// str：待解析的字符串; m：存储结果的容器; flag：键值对分隔符; trim：键的修饰函数
// 循环找到分隔键（= 前: key-last）和值（= 后: pos - (key + 1)）的字符串
// 将键和值解码（如 %20 → 空格）
#define PARSE_PARAM(str, m, flag, trim)                 \
    size_t pos = 0;                                     \
    do {                                                \
        size_t last = pos;                              \
        pos = str.find('=', pos);                       \
        if(pos == std::string::npos){                   \
            break;                                      \
        }                                               \
        size_t key = pos;                               \
        pos = str.find(flag, pos);                      \
                                                        \
        if (0) {                                                                                           \
            std::cout << "<key>:" << str.substr(last, key - last)                                          \
                      << " <decoded>:" << StringUtil::UrlDecode(str.substr(last, key - last))       \
                      << " <value>:" << str.substr(key + 1, pos - key - 1)                                 \
                      << " <decoded>:" << StringUtil::UrlDecode(str.substr(key + 1, pos - key - 1)) \
                      << std::endl;                                                                        \
        }                                                                                                  \
        m.insert(std::make_pair(StringUtil::UrlDecode(trim(str.substr(last, key - last))),                  \
                                StringUtil::UrlDecode(str.substr(key + 1, pos - key - 1))));                \
        if(pos == std::string::npos){                   \
            break;                                      \
        }                                               \
        pos++;                                          \
    }while(true);

    PARSE_PARAM(m_query, m_params, '&', );
    m_parserParamFlag |= 0x1;
}

void HttpRequest::initBodyParam(){
    // 已解析http消息体中的参数
    if(m_parserParamFlag & 0x2){
        return;
    }
    // 解析 HTTP 请求体（Body）中 application/x-www-form-urlencoded 格式的参数
    std::string content_type = getHeader("content-type");
    if(strcasestr(content_type.c_str(), "application/x-www-form-urlencoded") == nullptr){
        m_parserParamFlag |= 0x2;
        return;
    }
    // 如果存在，提取参数
    PARSE_PARAM(m_body, m_params, '&', );
    m_parserParamFlag |= 0x2;
}


void HttpRequest::initCookies(){
    // 已解析cookies
    if(m_parserParamFlag & 0x4){
        return;
    }

    std::string cookie = getHeader("Cookie");
    if(cookie.empty()){
        m_parserParamFlag |= 0x4;
        return;
    }
    // 默认去除首尾" \t\r\n"
    PARSE_PARAM(cookie, m_cookies, ';', StringUtil::Trim);
    m_parserParamFlag |= 0x4;
}

void HttpRequest::init(){
    // 是否保持连接
    // if(strcasecmp(conn.c_str(), "keep-alive") == 0){
    //     m_close = false;
    // } else{
    //     m_close = true;
    // }

    std::string conn = getHeader("Connection");
    if (!conn.empty()) {
        // 如果请求头明确要求关闭
        if (strcasecmp(conn.c_str(), "close") == 0) {
            m_close = true;
        } else {
            // 其他情况（如 keep-alive, upgrade 等）都当作非 close 对待
            m_close = false;
        }
    } else {
        // 如果没有 Connection 头，则根据 HTTP 版本判断
        // HTTP/1.1 默认是 keep-alive
        // HTTP/1.0 以及更早版本默认是 close
        if (m_version == 0x11) { // 0x11 代表 HTTP/1.1
            m_close = false;
        } else {
            m_close = true;
        }
    }
}

HttpResponse::HttpResponse(uint8_t version, bool close)
    : m_status(HttpStatus::OK)
    , m_version(version)
    , m_close(close)
    , m_websocket(false){
}

std::string HttpResponse::getHeader(const std::string& key, const std::string& def) const{
    auto it = m_headers.find(key);
    return it == m_headers.end() ? def : it->second;
}

void HttpResponse::setRedirect(const std::string& uri){
    m_status = HttpStatus::FOUND;
    setHeader("Location", uri);
}

void HttpResponse::setCookie(const std::string& key, const std::string& val,
                            time_t expired, const std::string& path,
                            const std::string& domain, bool secure){
    std::stringstream ss;
    ss << key << "=" << val;
    if(expired > 0){
        // Mon, 11 Aug 2025 14:30:45
        ss << ";expires=" << Time2Str(expired, "%a, %d %b %Y %H:%M:%S") << " GMT";
    }                            
    if(!domain.empty()){
        ss << ";domain=" << domain;
    }
    if(!path.empty()){
        ss << ";path=" << path;
    }
    if(secure){
        ss << ";secure";
    }
    m_cookies.push_back(ss.str());
}

std::string HttpResponse::toString() const {
    std::stringstream ss;
    dump(ss);
    return ss.str();
}

std::ostream &HttpResponse::dump(std::ostream &os) const {
    os << "HTTP/"
       << ((uint32_t)(m_version >> 4))
       << "."
       << ((uint32_t)(m_version & 0x0F))
       << " "
       << (uint32_t)m_status
       << " "
       << (m_reason.empty() ? HttpStatusToString(m_status) : m_reason)
       << "\r\n";

    for (auto &i : m_headers) {
        if (!m_websocket && strcasecmp(i.first.c_str(), "Connection") == 0) {
            continue;
        }
        os << i.first << ": " << i.second << "\r\n";
    }
    for (auto &i : m_cookies) {
        os << "Set-Cookie: " << i << "\r\n";
    }
    if (!m_websocket) {
        os << "Connection: " << (m_close ? "close" : "keep-alive") << "\r\n";
    }
    if (!m_body.empty()) {
        os << "Content-Length: " << m_body.size() << "\r\n\r\n"
           << m_body;
    } else {
        // os << "\r\n";
        os << "Content-Length: 0\r\n\r\n";
    }
    return os;
}

std::ostream& operator<<(std::ostream& os, const HttpRequest& req){
    return req.dump(os);
}

std::ostream& operator<<(std::ostream& os, const HttpResponse& rsp){
    return rsp.dump(os);
}

}
