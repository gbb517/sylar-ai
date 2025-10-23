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

}