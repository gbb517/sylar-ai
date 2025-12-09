#pragma once

#include "http/http_server.h"
#include "sylar/mutex.h"
#include "sylar/aiutil/aiHelper.h"

#include <unordered_map>
#include <string>
#include <vector>
#include <memory>

namespace http{

// 登录 / 注册 / 登出业务
class ChatLoginServlet;
class ChatRegisterServlet;
class ChatLogoutServlet;
class ChatVerifyCodeServlet;

// 聊天业务
class ChatServlet;
class ChatSendServlet;
class ChatHistoryServlet;

// 界面业务
class AIMenuServlet;
class ChatEntryServlet;

// 会话业务
class ChatCreateAndSendServlet;
class ChatSessionsServlet;
class ChatDeleteSessionServlet;

// 图像 / 语音 业务
// class AIUploadServlet;
// class AIUploadSendServlet;
class ChatSpeechServlet;
class ChatRecognitionServlet;

}

class ChatServer : public http::HttpServer{
public:
    typedef std::shared_ptr<ChatServer> ptr;
    typedef Mutex MutexType;

    /**
     * @brief 构造函数
     * @param io_worker 用于处理客户端IO和业务逻辑的IOManager
     * @param accept_worker 用于接收新连接的IOManager
     */
    ChatServer(IOManager* io_worker = IOManager::GetThis(),
               IOManager* accept_worker = IOManager::GetThis());

    /**
     * @brief 服务器初始化，包括数据库加载和路由设置
     */
    void initialize();  
    
    /**
     * @brief 获取会话用户信息
     */
    struct UserAuthorInfo{
        int user_id = -1;
        bool isLoggedIn = false;
    };
    UserAuthorInfo getAuthorStore(std::string& authorid);

    /**
     * @brief 加载用户历史对话信息
     */
    AIHelper::ptr loadHistoryForSession(int userId, std::string& sessionId);

    std::string getUsername(int userId);

private:
    // 允许 Servlet 访问服务器的共享状态
    // 登录 / 注册 / 登出业务
    friend class http::ChatLoginServlet;
    friend class http::ChatRegisterServlet;
    friend class http::ChatLogoutServlet;
    friend class ChatVerifyCodeServlet;

    // 聊天业务
    friend class http::ChatServlet;
    friend class http::ChatSendServlet;
    friend class http::ChatHistoryServlet;

    // 界面业务
    friend class http::AIMenuServlet;
    friend class http::ChatEntryServlet;

    // 会话业务
    friend class http::ChatCreateAndSendServlet;
    friend class http::ChatSessionsServlet;
    friend class http::ChatDeleteSessionServlet;

    // 图像 / 语音 业务
    // friend class http::AIUploadServlet;
    // friend class http::AIUploadSendServlet;
    friend class http::ChatSpeechServlet; 
    friend class ChatRecognitionServlet; 
    
    /**
     * @brief 从数据库加载历史聊天记录到内存
     */
    void loadChatHistoryFromDB();

    /**
     * @brief 从数据库加载某个用户的历史聊天记录到内存
     */
    void loadSessionsFromDB(int userid);

    /**
     * @brief 初始化路由表，将URL路径映射到Servlet
     */
    void initializeServlet();


private:
    /// 快速检查用户是否已登录  [UserID] -> [AuthorID]
    // std::unordered_map<int, std::string> m_onlineUserIndex;
    // MutexType m_mutexForOnlineUsersIndex;

    /// 存储每个用户的每个会话的AI助手实例 [userId][sessionId] -> AIHelper
    std::unordered_map<int, std::unordered_map<std::string, AIHelper::ptr>> m_chatInfomation;
    MutexType m_mutexForChatInfomation;

    // 识别结果
    // std::unordered_map<int, std::shared_ptr<ImageRecognizer>> ImageRecognizerMap;
	// std::mutex	mutexForImageRecognizerMap;

    // 对话映射表 [userid] -> [session1, session2...]
    // std::unordered_map<int, std::vector<std::string>> m_sessionsIdsMap;
	// MutexType m_mutexForSessionsId;

    // 安全会话记录 随机生成的用户登录id [authorId] -> 用户状态信息 {user_id, username, isLoggedIn};
    // 创建: 当用户成功登录时，为其创建一个新的条目。
    // 销毁: 当用户主动登出，或者会话超时（例如，30分钟无操作），或者服务器重启时，这个条目就应该被销毁
    
    // std::unordered_map<std::string, UserAuthorInfo> m_authorStore;
    // MutexType m_mutexForAuthorStore;
};

