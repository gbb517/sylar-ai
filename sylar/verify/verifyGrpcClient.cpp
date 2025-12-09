#include "verifyGrpcClient.h"
#include "sylar/config.h"

static ConfigVar<std::string>::ptr g_varifyserver_host
        = Config::Lookup("varifyserver.host", std::string("127.0.0.1"), "VarifyServer Host");

static ConfigVar<std::string>::ptr g_varifyserver_port
        = Config::Lookup("varifyserver.port", std::string("50051"), "VarifyServer Port");

#define RPCFailed 1011

VerifyGrpcClient::VerifyGrpcClient(){
    m_pool.reset(new RPCnPool(5, g_varifyserver_host->getValue(), g_varifyserver_port->getValue()));
}

GetVarifyRsp VerifyGrpcClient::GetVaifyCode(std::string email){
    ClientContext context;
    GetVarifyRsp reply;
    GetVarifyReq request;
    request.set_email(email);

    // 1. 取出连接
    auto stub = m_pool->getConnection();
    if(!stub){
        reply.set_error(RPCFailed);
        return reply;
    }

    // 2. RPC 调用
    Status status = stub->GetVarifyCode(&context, request, &reply);

    // 3. 归还连接
    m_pool->returnConnection(std::move(stub));

    if(status.ok()){
        return reply;
    }else{
        reply.set_error(RPCFailed);
        return reply;
    }
}
