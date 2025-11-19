/*
    语音合成tts的业务
*/
#pragma once

#include "sylar/http/servlet.h"
#include "sylar/chatServer.h"

class ChatServer;

namespace http{

class ChatSpeechServlet : public http::Servlet{
public:
    typedef std::shared_ptr<ChatSpeechServlet> ptr;

    explicit ChatSpeechServlet(ChatServer* server);

    /**
     * @brief 处理文本转语音 (TTS) 的请求
     */
    virtual int32_t handle(HttpRequest::ptr request,
        HttpResponse::ptr response,
        HttpSession::ptr session) override;
private:
    ChatServer* m_server;
};

}