#include "chatServlet.h"
#include "sylar/log.h"
#include "sylar/util/json_util.h"
#include <fstream>

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

http::ChatServlet::ChatServlet(ChatServer* server, const std::string& static_path)
    : Servlet("ChatServlet"), m_server(server){
    // static_path = "../sylar/sylar/resource"
    m_filePath = static_path + "/AI.html";
}

int32_t http::ChatServlet::handle(HttpRequest::ptr request,
                                HttpResponse::ptr response,
                                HttpSession::ptr session){
    try{
        // 1. 用户认证 (通过 Cookie)
        std::string authorid = request->getCookie("authorid");
        if (authorid.empty()) {
            throw std::runtime_error("Unauthorized: Missing authorId cookie.");
        }
        auto userinfo = m_server->getAuthorStore(authorid);
        if(!userinfo.isLoggedIn){
            // 如果未登录，可以选择重定向到登录页面
            response->setRedirect("/login"); // 假设登录页路径是 /login
            return 0;
        }
        int userid = userinfo.user_id;

        // 2. 读取 HTML 模板文件
        std::ifstream ifs(m_filePath, std::ios::binary);
        if(!ifs){
            SYLAR_LOG_ERROR(g_logger) << "HTML template file not found: " << m_filePath;
            // 如果模板文件丢失，这是一个服务器内部错误
            response->setStatus(HttpStatus::INTERNAL_SERVER_ERROR);
            response->setBody("<h1>500 Internal Server Error</h1><p>Chat template file is missing.</p>");
            response->setHeader("Content-Type", "text/html");
            return 0;
        }

        std::stringstream ss;
        ss << ifs.rdbuf();
        std::string htmlContent = ss.str();

        // 3. 动态注入用户信息
        // 查找 </head> 标签，并在其前插入包含用户信息的 <script> 标签
        size_t headEndpos = htmlContent.find("<head>");
        if(headEndpos != std::string::npos){
            std::string script = "\n<script>const userId = " + std::to_string(userid) + ";</script>\n";
            htmlContent.insert(headEndpos, script);
        }else{
            // 如果找不到 </head>，可以记录一个警告，但仍然返回页面
            SYLAR_LOG_WARN(g_logger) << "Could not find </head> tag in " << m_filePath 
                                     << " to inject user info.";
        }

        // 4. 构建成功响应
        response->setStatus(HttpStatus::OK);
        response->setHeader("Content-Type", "text/html; charset=utf-8");
        response->setBody(htmlContent);
    } catch(const std::exception& e) {
        // 统一异常处理 
        SYLAR_LOG_ERROR(g_logger) << "Exception in ChatServlet: " << e.what();
        
        // 对于认证失败，返回 401
        if (std::string(e.what()).find("Unauthorized") != std::string::npos) {
            response->setStatus(HttpStatus::UNAUTHORIZED);
        } else {
            response->setStatus(HttpStatus::INTERNAL_SERVER_ERROR);
        }
        
        Json::Value failureResp;
        failureResp["status"] = "error";
        failureResp["message"] = e.what();
        response->setHeader("Content-Type", "application/json");
        response->setBody(JsonUtil::ToString(failureResp));
        response->setClose(true);
    } 
    return 0;
}
