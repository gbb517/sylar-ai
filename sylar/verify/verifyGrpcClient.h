#include <grpcpp/grpcpp.h>
#include "message.grpc.pb.h"
#include <queue>
#include <mutex>
#include <condition_variable>
#include <atomic>

#include "sylar/singleton.h"

using grpc::Channel;
using grpc::ClientContext;
using grpc::Status;
using message::VarifyService;
using message::GetVarifyReq;
using message::GetVarifyRsp;

class RPCnPool{
public:
    RPCnPool(size_t poolSize, std::string host, std::string port)
        : m_poolSize(poolSize), m_host(host), m_port(port){
        for(size_t i = 0; i < m_poolSize; i++){
            // 创建Channel
            std::shared_ptr<Channel> channel = grpc::CreateChannel(
                m_host + ":" + m_port, grpc::InsecureChannelCredentials());
            // 创建Stub传入队列
            m_connections.emplace(VarifyService::NewStub(channel));
        }
    }

    ~RPCnPool(){
        std::lock_guard<std::mutex> lock(m_mutex);
        Close();
        while(!m_connections.empty()){
            m_connections.pop();
        }
    }

    // 获取连接
    std::unique_ptr<VarifyService::Stub> getConnection(){
        std::unique_lock<std::mutex> lock(m_mutex);
        // 直到有空闲连接或停止
        m_cond.wait(lock, [this](){
            if(m_stop) return true;
            return !m_connections.empty();
        });

        if(m_stop) return nullptr;

        auto stub = std::move(m_connections.front());
        m_connections.pop();
        return stub;
    }

    // 归还连接
    void returnConnection(std::unique_ptr<VarifyService::Stub> stub){
        std::lock_guard<std::mutex> lock(m_mutex);
        if(m_stop) return ;
        m_connections.emplace(std::move(stub));
        // 提醒有空闲连接
        m_cond.notify_one();
    }

    void Close(){
        m_stop = true;
        // 提醒停止
        m_cond.notify_all();
    }

private:
    std::atomic<bool> m_stop;
    size_t m_poolSize;
    std::string m_host;
    std::string m_port;
    std::queue<std::unique_ptr<VarifyService::Stub>> m_connections;
    std::mutex m_mutex;
    std::condition_variable m_cond;
};

// 客户端管理类
class VerifyGrpcClient : public Singleton<VerifyGrpcClient>{
    friend class Singleton<VerifyGrpcClient>;
public:
    GetVarifyRsp GetVaifyCode(std::string email);

private:
    VerifyGrpcClient();
    std::unique_ptr<RPCnPool> m_pool;
};