#include "chatRegisterServlet.h"
#include "sylar/util/json_util.h"
#include "sylar/log.h"
#include "sylar/db/mysql.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

http::ChatRegisterServlet::ChatRegisterServlet(ChatServer* server)
    : Servlet("ChatRegisterServlet"), m_server(server) {}


int32_t http::ChatRegisterServlet::handle(HttpRequest::ptr request,
                                        HttpResponse::ptr response,
                                        HttpSession::ptr session){
    response->setHeader("Content-Type", "application/json");             
    
    try{
        // 1. 解析和验证请求 
        std::string body = request->getBody();
        if(body.empty()){
            throw std::invalid_argument("Request body is empty.");
        }
        Json::Value parsed_body;
        if (!JsonUtil::FromString(parsed_body, body)) {
            throw std::invalid_argument("Failed to parse JSON body.");
        }
        // 获取用户名 密码 
        std::string username = JsonUtil::GetString(parsed_body, "username");
        std::string password = JsonUtil::GetString(parsed_body, "password");
        if (username.empty() || password.empty()) {
            throw std::invalid_argument("'username' and 'password' are required.");
        }
        // 2. 注册新用户
        int userId = insertUser(username, password);
        if (userId > 0) {
            // --- 注册成功 ---
            Json::Value successResp;
            successResp["status"] = "success";
            successResp["message"] = "Register successful";
            successResp["userId"] = userId;
            
            response->setStatus(HttpStatus::OK); // 200 OK
            response->setBody(JsonUtil::ToString(successResp));
        } else if(userId == -1) {
            // --- 用户名已存在 ---
            Json::Value failureResp;
            failureResp["status"] = "error";
            failureResp["message"] = "Username already exists";
            
            response->setStatus(HttpStatus::CONFLICT); // 409 Conflict 是更语义化的状态码
            response->setBody(JsonUtil::ToString(failureResp));
        } else {
            // --- 其他数据库错误 ---
            throw std::runtime_error("Database operation failed during registration.");
        }
    } catch (const std::exception& e) {
        // --- 统一异常处理 ---
        SYLAR_LOG_ERROR(g_logger) << "Exception in ChatRegisterServlet: " << e.what();
        Json::Value failureResp;
        failureResp["status"] = "error";
        failureResp["message"] = e.what();
        
        response->setStatus(HttpStatus::BAD_REQUEST); // 400 Bad Request
        response->setBody(JsonUtil::ToString(failureResp));
    }
    return 0;
}

int http::ChatRegisterServlet::insertUser(std::string& username, std::string& password){
    // 获取一个数据库连接
    auto db = MySQLMgr::GetInstance()->get("aichat");
    if (!db) {
        SYLAR_LOG_ERROR(g_logger) << "Failed to get MySQL connection";
        return -1; // 表示数据库连接错误
    }
    // 使用事务来保证“检查”和“插入”的原子性
    auto trans = MySQLTransaction::Create(db, false);
    if (!trans) {
        SYLAR_LOG_ERROR(g_logger) << "Failed to begin transaction";
        return -2;
    }

    try{
        // 1. 在事务中检查用户是否存在
        auto res = db->queryStmt("SELECT id FROM users WHERE username = ? FOR UPDATE", username);
        if (!res) {
            SYLAR_LOG_ERROR(g_logger) << "Check user existence failed: " << db->getErrStr();
            trans->rollback();
            return -2;
        }
        if(res->next()){
            // 用户已存在
            trans->rollback(); // 回滚事务，释放锁
            return -1;
        }
        // 2. 用户不存在，执行插入操作
        int rt = db->execStmt("INSERT INTO users (username, password) VALUES (?, ?)", username, password);
        if (rt != 0) {
            SYLAR_LOG_ERROR(g_logger) << "Insert user failed: " << db->getErrStr();
            trans->rollback();
            return -2;
        }
        // 3. 获取新插入用户的 ID
        int64_t lastId = db->getLastInsertID();
        
        // 4. 提交事务
        if (trans->commit()) {
            return lastId;
        } else {
            SYLAR_LOG_ERROR(g_logger) << "Transaction commit failed: " << db->getErrStr();
            // 尝试回滚
            trans->rollback();
            return -2;
        }

    } catch (const std::exception& e) {
        SYLAR_LOG_ERROR(g_logger) << "Exception during user insertion: " << e.what();
        trans->rollback();
        return -2;
    }

}   