#include "MQConsumer.h"
#include "sylar/db/mysql.h"
#include "sylar/util/json_util.h"
#include "sylar/log.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

MQConsumer::MQConsumer(const std::string& host, const std::string& queue, int concurrency)
    : m_queue(queue), m_concurrency(concurrency), m_host(host){
    // 从配置中加载更详细的MQ连接信息
    Config::LoadFromConfDir(EnvMgr::GetInstance()->getConfigPath());
    m_port = Config::Lookup<int>("mq.port", 5672, "RabbitMQ Port")->getValue();
    m_vhost = Config::Lookup<std::string>("mq.vhost", "/", "RabbitMQ VHost")->getValue();
    m_user = Config::Lookup<std::string>("mq.user", "guest", "RabbitMQ User")->getValue();
    m_password = Config::Lookup<std::string>("mq.password", "guest", "RabbitMQ Password")->getValue();  
    
}

void MQConsumer::start(IOManager::ptr& scheduler){
    SYLAR_LOG_INFO(g_logger) << "Starting " << m_concurrency << " MQ consumer coroutines for queue: " << m_queue;
    for (int i = 0; i < m_concurrency; ++i) {
        scheduler->schedule(std::bind(&MQConsumer::worker_coroutine, this));
    }
}

void MQConsumer::worker_coroutine(){
    // 轮询
    while(true){
        try{
            // 1. 建立连接和 Channel
            AmqpClient::Channel::ptr_t channel = AmqpClient::Channel::Create(
                                                                    m_host,       // 主机
                                                                    m_port,       // 端口
                                                                    m_user,       // 用户名
                                                                    m_password,   // 密码
                                                                    m_vhost      // vhost
                                                                );

            // 声明队列
            channel->DeclareQueue(m_queue, false, true, false, false);

            // 开始消费
            std::string consumer_tag = channel->BasicConsume(m_queue, "", true, false, false, 1);
            SYLAR_LOG_INFO(g_logger) << "Consumer started with tag: " << consumer_tag;

            // 2. 消费循环
            while(true){
                // 尝试获取消息
                AmqpClient::Envelope::ptr_t envelope;
                bool success = channel->BasicConsumeMessage(consumer_tag, envelope, 500); // 0.5秒超时
                if(!success){
                    // 超时，队列中暂时没有消息，协程让出执行权
                    // Fiber::GetThis()->yield();
                    continue;
                }
                // 3. 处理消息 - json内容
                std::string message_body = envelope->Message()->Body();
                try {
                    executeMysql(message_body);
                    // 确认消息
                    channel->BasicAck(envelope);
                } catch (const std::exception& e) {
                    SYLAR_LOG_ERROR(g_logger) << "Error processing message: " << e.what() 
                                              << ", message body: " << message_body;
                    // 拒绝消息，并让其重回队列
                    channel->BasicReject(envelope, true);
                }
            }
        } catch (const std::exception& e) {
            // 4. 异常处理 (通常是连接错误)
            SYLAR_LOG_ERROR(g_logger) << "Reconnecting in 5 seconds : " << e.what();
            // 等待5秒后重连
            sleep(5);
        }
    }
}

void MQConsumer::executeMysql(const std::string& message_body){
    // 1. 解析 JSON
    // SYLAR_LOG_INFO(g_logger) << "MQConsumer executeMysql: " << message_body;
    Json::Value task_payload;
    if(!JsonUtil::FromString(task_payload, message_body)){
        throw std::runtime_error("Failed to parse message body as JSON");
    }

    // 2. 获取数据库连接
    const std::string db_name = "aichat";
    auto db = MySQLMgr::GetInstance()->get(db_name);
    if (!db) {
        throw std::runtime_error("Failed to get MySQL connection from pool: " + db_name);
    }

    // 3. 获取操作类型
    std::string op_type = task_payload["op_type"].asString();
    if (op_type.empty()) {
        throw std::runtime_error("Failed to get op_type to operate.");
    }
    const Json::Value& data = task_payload["data"];
    
    int rt = 0;
    // sql 操作
    if(op_type == "INSERT_MESSAGE"){
        // 预处理语句
        const char* sql = "INSERT INTO chat_message (id, username, session_id, is_user, content, ts, modelType) "
                        "VALUES (?, ?, ?, ?, ?, ?, ?)";
        rt = db->execStmt(sql, 
                            JsonUtil::GetInt32(data, "id"),
                            JsonUtil::GetString(data, "username"),
                            JsonUtil::GetString(data, "session_id"),
                            data.isMember("is_user") && data["is_user"].asBool() ? 1 : 0,
                            JsonUtil::GetString(data, "content"),
                            JsonUtil::GetInt64(data, "ts"),
                            JsonUtil::GetString(data, "modelType"));
        SYLAR_LOG_INFO(g_logger) << "Executed INSERT_MESSAGE. sessionId=" 
                                 << JsonUtil::GetString(data, "session_id") 
                                 << ", userId=" << JsonUtil::GetInt32(data, "id");
    } else if(op_type == "DELETE_MESSAGE"){
        const char* sql = "DELETE FROM chat_message WHERE session_id = ? AND id = ?";
        rt = db->execStmt(sql,
                        JsonUtil::GetString(data, "session_id"), 
                        JsonUtil::GetInt32(data, "id")           
        );
        SYLAR_LOG_INFO(g_logger) << "Executed DELETE_SESSION. sessionId=" 
                                 << JsonUtil::GetString(data, "session_id") 
                                 << ", userId=" << JsonUtil::GetInt32(data, "id");
    }
    
    if(rt != 0){
        throw std::runtime_error("MySQL execStmt failed: " + db->getErrStr());
    }
}
