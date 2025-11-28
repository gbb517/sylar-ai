#include "sylar/chatServer.h"
#include "sylar/log.h"
#include "sylar/db/mysql.h"
#include "sylar/env.h"

#include "chatServlets/aiMenuServlet.h"
#include "chatServlets/chatCreateAndSendServlet.h"
#include "chatServlets/chatEntryServlet.h"
#include "chatServlets/chatHistoryServlet.h"
#include "chatServlets/chatLoginServlet.h"
#include "chatServlets/chatLogoutServlet.h"
#include "chatServlets/chatRegisterServlet.h"
#include "chatServlets/chatSendServlet.h"
#include "chatServlets/chatServlet.h"
#include "chatServlets/chatSessionsServlet.h"
#include "chatServlets/chatSpeechServlet.h"
#include "chatServlets/chatDeleteSessionServlet.h"
#include "chatServlets/chatRecognitionServlet.h"


static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

ChatServer::ChatServer(IOManager* io_worker, IOManager* accept_worker)
    : http::HttpServer(true, IOManager::GetThis(), io_worker, accept_worker) {
    // 设置服务器名称，这也会用于默认的404页面
    setName("ChatServer/1.0");    
}

void ChatServer::initialize(){
    SYLAR_LOG_INFO(g_logger) << "ChatServer initializing...";

    // 1. 初始化路由
    initializeServlet();

    // 2. 从数据库加载历史数据
    loadChatHistoryFromDB();

    SYLAR_LOG_INFO(g_logger) << "ChatServer initialization complete!";
}

void ChatServer::initializeServlet(){
    // 获取内置的 Servlet 调度器
    auto dispatch = getServletDispatch();

    // 注册所有业务处理
    // 将 this 指针传递给 Servlet，以便 Servlet 能回调和访问 ChatServer 的共享数据
    dispatch->addServlet("/", std::make_shared<http::ChatEntryServlet>(EnvMgr::GetInstance()->getConfigPath()));
    dispatch->addServlet("/entry", std::make_shared<http::ChatEntryServlet>(EnvMgr::GetInstance()->getConfigPath()));

    dispatch->addServlet("/login", std::make_shared<http::ChatLoginServlet>(this));
    dispatch->addServlet("/menu", std::make_shared<http::AIMenuServlet>(this, EnvMgr::GetInstance()->getConfigPath()));
    dispatch->addServlet("/register", std::make_shared<http::ChatRegisterServlet>(this));
    dispatch->addServlet("/user/logout", std::make_shared<http::ChatLogoutServlet>(this));

    dispatch->addServlet("/chat", std::make_shared<http::ChatServlet>(this, EnvMgr::GetInstance()->getConfigPath()));
    dispatch->addServlet("/chat/send", std::make_shared<http::ChatSendServlet>(this));
    dispatch->addServlet("/chat/history", std::make_shared<http::ChatHistoryServlet>(this));
    dispatch->addServlet("/chat/send-new-session", std::make_shared<http::ChatCreateAndSendServlet>(this));
    dispatch->addServlet("/chat/delete-session", std::make_shared<http::ChatDeleteSessionServlet>(this));
    dispatch->addServlet("/chat/sessions", std::make_shared<http::ChatSessionsServlet>(this));
    dispatch->addServlet("/chat/tts", std::make_shared<http::ChatSpeechServlet>(this));
    dispatch->addServlet("/chat/recognize", std::make_shared<http::ChatRecognitionServlet>(this));

    // dispatch->addServlet("/upload", std::make_shared<http::AIUploadServlet>(this));
    // dispatch->addServlet("/upload/send", std::make_shared<http::AIUploadSendServlet>(this));
}

void ChatServer::loadChatHistoryFromDB(){
    SYLAR_LOG_INFO(g_logger) << "Loading chat history from database...";

    // 查询--内部会自动登录,使用连接池连接mysql
    auto res = MySQLUtil::Query("aichat", "SELECT id, username,session_id, is_user, content, ts FROM chat_message ORDER BY ts ASC, id ASC");

    if (!res) {
        SYLAR_LOG_ERROR(g_logger) << "Failed to load chat history from MySQL.";
        return;
    }

    int count = 0;
    while(res->next()){
        int64_t userid = res->getInt64(0);
        std::string username = res->getString(1);
        std::string sessionid = res->getString(2);
        std::string content = res->getString(4);
        int64_t ts = res->getInt64(5);
        SYLAR_LOG_INFO(g_logger) << count << "th [" << userid << "]-[ " << sessionid << "]: " << content;
        // 写入chat消息
        MutexType::Lock lock(m_mutexForChatInfomation);

        // 获取用户的会话记录--将dp数据更新到map中
        auto& usersessions = m_chatInfomation[userid];

        AIHelper::ptr helper;
        auto itsession = usersessions.find(sessionid);
        if(itsession == usersessions.end()){
            helper = std::make_shared<AIHelper>();
            usersessions[sessionid] = helper;
        }else{
            helper = itsession->second;
        }

        // map存入会话记录
        helper->restoreMessage(content, ts);
        count++;
    }
    SYLAR_LOG_INFO(g_logger) << "Loaded " << count << " chat messages from database.";
}

ChatServer::UserAuthorInfo ChatServer::getAuthorStore(std::string& authorid){
    MutexType::Lock lock(m_mutexForAuthorStore);
    return m_authorStore.find(authorid) != m_authorStore.end() ? m_authorStore[authorid] : UserAuthorInfo(-1, "", false);
}

// 返回用户该模型下的 最新历史对话，在历史对话加载操作中存入m_chatInfomation
AIHelper::ptr ChatServer::loadHistoryForSession(int userId, std::string& sessionId){
    SYLAR_LOG_INFO(g_logger) << "Cache miss for AIHelper. Loading history from DB for userId=" 
                             << userId << ", sessionId=" << sessionId;
    // 创建一个新的 AIHelper 实例
    auto aiHelper = std::make_shared<AIHelper>(); 
    
    // 从数据库查询该对话的所有历史消息
    auto db = MySQLMgr::GetInstance()->get("aichat");
    if (!db) {
        SYLAR_LOG_ERROR(g_logger) << "Failed to get MySQL connection for history loading.";
        // 加载失败，返回一个空的 AIHelper，保证对话可以继续
        return aiHelper;
    }

    // 使用预处理语句查询
    auto res = db->queryStmt("SELECT content, ts FROM chat_message WHERE id = ? AND session_id = ? ORDER BY ts ASC", 
                             userId, sessionId);
    if (!res) {
        SYLAR_LOG_ERROR(g_logger) << "Query chat history failed: " << db->getErrStr();
        return aiHelper;
    }

    // 遍历结果集，恢复 AIHelper 的 messages 状态
    while(res->next()){
        std::string content = res->getString(0);
        long long ts = res->getInt64(1);
        aiHelper->restoreMessage(content, ts);
    }

    SYLAR_LOG_INFO(g_logger) << "Loaded " << aiHelper->getMessages().size() 
                             << " messages for userId=" << userId << ", sessionId=" << sessionId;

    return aiHelper;
}