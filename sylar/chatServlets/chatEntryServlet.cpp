#include "chatEntryServlet.h"
#include "sylar/log.h"
#include <fstream>

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

http::ChatEntryServlet::ChatEntryServlet(const std::string& static_path)
    : Servlet("ChatEntryServlet"){
    // 构造完整的文件路径
    // ../sylar/resource/entry.html
    m_filePath = static_path + "/entry.html";    
}


int32_t http::ChatEntryServlet::handle(HttpRequest::ptr request,
                                    HttpResponse::ptr response,
                                    HttpSession::ptr session){
    // 1. 打开文件                                    
    std::ifstream ifs(m_filePath, std::ios::binary);  
    if (!ifs) {
        // 文件不存在或无法打开
        SYLAR_LOG_WARN(g_logger) << "File not found or cannot be opened: " << m_filePath;
        
        // 返回一个标准的 404 Not Found 响应
        // 创建一个临时的 NotFoundServlet 实例来处理
        NotFoundServlet::ptr notFound = std::make_shared<NotFoundServlet>("MyChatServer/1.0");
        return notFound->handle(request, response, session);
    }       

    // 2. 读取文件内容到 stringstream      
    std::stringstream ss;
    ss << ifs.rdbuf();
    std::string fileContent = ss.str();
    
    // 3. 构建成功响应--按照文件内容设置页面
    response->setStatus(HttpStatus::OK);
    response->setHeader("Content-Type", "text/html; charset=utf-8"); // 指定编码是个好习惯
    response->setBody(fileContent);   
    
    return 0;
}