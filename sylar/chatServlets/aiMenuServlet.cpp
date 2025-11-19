#include "aiMenuServlet.h"
#include "sylar/log.h"
#include "sylar/util/json_util.h"
#include "fstream"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

http::AIMenuServlet::AIMenuServlet(ChatServer* server, const std::string& static_path)
    : Servlet("AIMenuServlet"), m_server(server){
    m_templatePath = static_path + "/menu.html";
    // 获取默认的 404 处理器
    m_notFoundServlet = std::make_shared<NotFoundServlet>("AIMenuServlet/1.0");
}

int32_t http::AIMenuServlet::handle(HttpRequest::ptr request,
                                    HttpResponse::ptr response,
                                    HttpSession::ptr session){
    try{
        // 1. 用户认证 (通过 Cookie)
        std::string authorid = request->getCookie("authorid");
        if(authorid.empty()){
            throw std::runtime_error("Unauthorized: Missing authorId cookie.");
        }    
        auto userinfo = m_server->getAuthorStore(authorid);
        if(!userinfo.isLoggedIn){
            throw std::runtime_error("Unauthorized: Invalid session.");
        }
        int userid = userinfo.user_id;

        // 2. 读取 HTML 模板文件
        std::ifstream ifs(m_templatePath, std::ios::binary);
        if(!ifs){
            SYLAR_LOG_WARN(g_logger) << "HTML template not found: " << m_templatePath;
            // 模板文件找不到，委托给 NotFoundServlet 处理
            return m_notFoundServlet->handle(request, response, session);
        }
        std::stringstream ss;
        ss << ifs.rdbuf();
        std::string htmlContent = ss.str();

        // 3. 动态注入数据 寻找 </head> 标签
        size_t headEndpos = htmlContent.find("</head>");
        if(headEndpos != std::string::npos){
            std::string scriptToInject = "<script>const userId = " 
                                       + std::to_string(userid) 
                                       + ";</script>\n";
        } else{
            SYLAR_LOG_WARN(g_logger) << "Cannot find </head> tag in template: " << m_templatePath;
        }
        
        // 4. 构建成功响应 
        response->setStatus(HttpStatus::OK);
        response->setHeader("Content-Type", "text/html; charset=utf-8");
        response->setBody(htmlContent); // setBody 会自动处理 Content-Length

    } catch(const std::exception& e){
        // 统一异常处理
        SYLAR_LOG_ERROR(g_logger) << "Exception in AIMenuServlet: " << e.what();
        
        // 发生错误时，可以返回一个 JSON 错误，也可以重定向到错误页面
        // 这里我们返回 JSON 错误
        Json::Value failureResp;
        failureResp["status"] = "error";
        failureResp["message"] = e.what();
        
        if (std::string(e.what()).find("Unauthorized") != std::string::npos) {
            response->setStatus(HttpStatus::UNAUTHORIZED);
        } else {
            response->setStatus(HttpStatus::INTERNAL_SERVER_ERROR);
        }
        
        response->setHeader("Content-Type", "application/json");
        response->setBody(JsonUtil::ToString(failureResp));
        response->setClose(true);

    }       
    return 0;                            
}