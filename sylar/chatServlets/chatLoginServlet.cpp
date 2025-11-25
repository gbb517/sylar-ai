#include "chatLoginServlet.h"
#include "sylar/aiutil/aiSessionIdGenerator.h"
#include "sylar/util/json_util.h"
#include "sylar/db/mysql.h"
#include "sylar/log.h"
#include "sylar/util.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

http::ChatLoginServlet::ChatLoginServlet(ChatServer* server)
    : http::Servlet("ChatLoginServlet")
    , m_server(server){
}

int32_t http::ChatLoginServlet::handle(http::HttpRequest::ptr request,
            http::HttpResponse::ptr response,
            http::HttpSession::ptr session){
    // 检查 Content-Type
    std::string contentType = request->getHeader("Content-Type");
    std::string body = request->getBody();

    if (body.empty() || contentType.find("application/json") == std::string::npos) {
        response->setStatus(http::HttpStatus::BAD_REQUEST);
        response->setBody("{\"status\":\"error\", \"message\":\"Invalid request format. Expecting JSON body.\"}");
        response->setHeader("Content-Type", "application/json");
        return 0;
    }

    try{
        // 1. 解析 JSON 请求体
        Json::Value parsed_body;
        if (!JsonUtil::FromString(parsed_body, body)) {
            throw std::invalid_argument("Failed to parse JSON body.");
        }
        std::string username = JsonUtil::GetString(parsed_body, "username");
        std::string password = JsonUtil::GetString(parsed_body, "password");
        if (username.empty() || password.empty()) {
            throw std::invalid_argument("'username' and 'password' are required.");
        }
        // 查询数据库验证用户是否存在
        int userId = queryUserId(username, password);
        // 验证成功
        if(userId != -1){
            // 2. 检查用户是否已在线
            bool is_already_on = false;
            {
                // m_mutexForAuthorStore 大锁锁两个结构
                MutexType::Lock lock(m_server->m_mutexForAuthorStore);
                // 存在即在线
                if(m_server->m_onlineUserIndex.count(userId)){
                    is_already_on = true;
                }
            }
            if(is_already_on){
                // 用户已登录，拒绝重复登录
                Json::Value failureResp;
                failureResp["success"] = false;
                failureResp["error"] = "User already logged in."; // 乱码已修正

                SYLAR_LOG_INFO(g_logger) << "[ "<< userId << "] Login unsuccess error: User already logged in.";
                
                response->setStatus(http::HttpStatus::FORBIDDEN); // 403
                response->setHeader("Content-Type", "application/json");
                response->setBody(JsonUtil::ToString(failureResp));
                return 0;
            }
            // 3. 用户不在线 创建 用户会话标识id -- 用cookie发送 authorid（安全验证）
            AISessionIdGenerator::ptr authorid_gen(new AISessionIdGenerator);
            std::string authorid = authorid_gen->generate(); // 生成随机 authorid
            // 同时更新主存储和反向索引
            ChatServer::UserAuthorInfo userInfo;
            userInfo.user_id = userId;
            userInfo.username = username;
            userInfo.isLoggedIn = true;
            {
                MutexType::Lock lock(m_server->m_mutexForAuthorStore);
                m_server->m_authorStore[authorid] = userInfo;
                m_server->m_onlineUserIndex[userId] = authorid;
            }
            // 4. 设置 Cookie
            response->setCookie("authorid", authorid, time(0) + 3600, "/");

            // 5. 构建成功响应
            Json::Value successResp;
            successResp["success"] = true;
            successResp["userId"] = userId;
            successResp["authorid"] = authorid;
            response->setStatus(HttpStatus::OK);
            response->setHeader("Content-Type", "application/json"); 
            response->setBody(JsonUtil::ToString(successResp));

            SYLAR_LOG_INFO(g_logger) << "Login success [ " << userId << " ]-[ " << authorid <<"]";
            return 0;
        }else{
            // 未知用户名
            Json::Value failureResp;
            failureResp["status"] = "error";
            failureResp["message"] = "Invalid username or password."; 
            
            response->setStatus(http::HttpStatus::UNAUTHORIZED); // 401
            response->setHeader("Content-Type", "application/json");
            response->setBody(JsonUtil::ToString(failureResp));
            return 0;
        }
    }catch(const std::exception& e){
        SYLAR_LOG_ERROR(g_logger) << "Exception in ChatLoginServlet: " << e.what();
        Json::Value failureResp;
        failureResp["status"] = "error";
        failureResp["message"] = e.what();
        
        response->setStatus(http::HttpStatus::BAD_REQUEST); // 400
        response->setHeader("Content-Type", "application/json");
        response->setBody(JsonUtil::ToString(failureResp));
        return 0;
    }
    return 0;
}

int http::ChatLoginServlet::queryUserId(std::string& username, std::string& password){
    // 数据库连接池和预处理语句 查询
    auto db = MySQLMgr::GetInstance()->get("aichat");
    if(!db){
        SYLAR_LOG_ERROR(g_logger) << "Failed to get MySQL connection";
        return -1;
    }
    // 使用预处理语句防止 SQL 注入
    auto res = db->queryStmt("SELECT id FROM users WHERE username = ? AND password = ?", username, password);
    if(!res){
        SYLAR_LOG_ERROR(g_logger) << "Query failed: " << db->getErrStr();
        return -1;
    }

    if(res->next()){
        return res->getInt32(0);
    }
    return -1; // 没有匹配的用户
}