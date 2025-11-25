#pragma once

#include "../streams/socket_stream.h"
#include "http.h"

namespace http{

/**
 * @brief HTTPSession封装
 */
class HttpSession : public SocketStream{
public:
    typedef std::shared_ptr<HttpSession> ptr;

    /**
     * @brief 构造函数
     * @param[in] sock Socket类型
     * @param[in] owner 是否托管
     */
    HttpSession(Socket::ptr sock, bool owner = true);

    /**
     * @brief 接收HTTP请求
     */
    HttpRequest::ptr recvRequest();

    /**
     * @brief 发送HTTP响应
     * @param[in] rsp HTTP响应
     * @return >0 发送成功
     *         =0 对方关闭
     *         <0 Socket异常
     */
    int sendResponse(HttpResponse::ptr rsp);

    /**
     * @brief 发送HTTP响应头 (流式传输)
     * @param[in] rsp 响应对象
     * @return >0 发送成功
     */
    int sendResponseHeaders(HttpResponse::ptr rsp);

    /**
     * @brief 发送一个数据块 (Chunk)
     * @param[in] data 数据内容
     * @return >0 发送成功
     */
    int sendChunk(const std::string& data);

    /**
     * @brief 发送流式传输结束标记
     */
    int sendChunkEnd();
};

};