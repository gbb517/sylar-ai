#include "http_session.h"
#include "http_parser.h"

namespace http{

HttpSession::HttpSession(Socket::ptr sock, bool owner)
    : SocketStream(sock, owner){
}

HttpRequest::ptr HttpSession::recvRequest(){
    // 初始化解析器和缓冲区​
    HttpRequestParser::ptr parser(new HttpRequestParser);
    uint64_t buff_size = HttpRequestParser::GetHttpRequestBufferSize();
    std::shared_ptr<char> buffer(
        new char[buff_size], [](char *ptr){
            delete[] ptr;
        });
    char *data = buffer.get();
    int offset = 0;
    // 循环读取和解析数据​
    do{
        // 已解析的已经前移去除
        int len = read(data + offset, buff_size - offset);
        if(len <= 0){
            close();
            return nullptr;
        }
        // 当前读取的 加上 上次未解析到的
        len += offset;
        size_t nparsed = parser->execute(data, len);
        if(parser->hasError()){
            close();
            return nullptr;
        }
        // 剩余未解析数据长度
        offset = len - nparsed;
        if(offset == (int)buff_size){
            close();
            return nullptr;
        }
        if(parser->isFinished()){
            break;
        }
    }while(true);
    // 与sylar的HTTP解析库不一样的是，nodejs/http-parser解析结束时body部分已经解析完了，所以这里不再需要单独读取body

    // int64_t length = parser->getContentLength();
    // if (length > 0) {
    //     std::string body;
    //     body.resize(length);

    //     int len = 0;
    //     if (length >= offset) {
    //         memcpy(&body[0], data, offset);
    //         len = offset;
    //     } else {
    //         memcpy(&body[0], data, length);
    //         len = length;
    //     }
    //     length -= offset;
    //     if (length > 0) {
    //         if (readFixSize(&body[len], length) <= 0) {
    //             close();
    //             return nullptr;
    //         }
    //     }
    //     parser->getData()->setBody(body);
    // }

    parser->getData()->init();
    return parser->getData();

}

int HttpSession::sendResponse(HttpResponse::ptr rsp){
    std::stringstream ss;
    ss << *rsp;
    std::string data = ss.str();
    // int rt = writeFixSize(data.c_str(), data.size());
    // // 确保数据发送完毕
    // if(rt > 0 && m_socket) {
    //     // 等待数据发送完毕
    //     m_socket->setSendTimeout(1000); // 设置发送超时
    // }
    // return rt;

    return writeFixSize(data.c_str(), data.size());
}

// 发送响应头，不包含 Body，且强制设置 Transfer-Encoding: chunked
int HttpSession::sendResponseHeaders(HttpResponse::ptr rsp){
    std::stringstream ss;
    ss << "HTTP/"
       << ((uint32_t)(rsp->getVersion() >> 4))
       << "."
       << ((uint32_t)(rsp->getVersion() & 0x0F))
       << " "
       << (uint32_t)rsp->getStatus()
       << " "
       << (rsp->getReason().empty() ? HttpStatusToString(rsp->getStatus()) : rsp->getReason())
       << "\r\n";
    // 强制使用 chunked，且移除 Content-Length
    rsp->setHeader("Transfer-Encoding", "chunked");
    rsp->delHeader("Content-Length");
    rsp->setHeader("Content-Type", "text/event-stream");
    rsp->setHeader("Cache-Control", "no-cache");
    rsp->setHeader("Connection", "keep-alive");

    for (auto &i : rsp->getHeaders()) {
        if (strcasecmp(i.first.c_str(), "Connection") == 0) continue;
        ss << i.first << ": " << i.second << "\r\n";
    }

    ss << "Connection: keep-alive\r\n"; // 保持连接
    ss << "\r\n"; // 头部结束

    std::string data = ss.str();
    return writeFixSize(data.c_str(), data.size());
}

// 发送 Chunk 数据： <16进制长度>\r\n<数据>\r\n
int HttpSession::sendChunk(const std::string& data){
    if (data.empty()) return 0;
    std::stringstream ss;
    ss << std::hex << data.size() << "\r\n" << data << "\r\n";
    std::string chunk = ss.str();
    return writeFixSize(chunk.c_str(), chunk.size());
}

// 发送结束块： 0\r\n\r\n
int HttpSession::sendChunkEnd(){
    return writeFixSize("0\r\n\r\n", 5);
}

}