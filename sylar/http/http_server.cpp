#include "http_server.h"
#include "../log.h"

namespace http
{

    static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

    HttpServer::HttpServer(bool keepalive, IOManager *worker, IOManager *io_worker, IOManager *accept_worker)
        : TcpServer(worker, io_worker, accept_worker), m_isKeepalive(keepalive)
    {

        m_dispatch.reset(new ServletDispatch);
        m_type = "http";
    }

    void HttpServer::setName(const std::string &v)
    {
        TcpServer::setName(v);
        m_dispatch->setDefault(std::make_shared<NotFoundServlet>(v));
    }

    void HttpServer::handleClient(Socket::ptr client)
    {
        SYLAR_LOG_DEBUG(g_logger) << "handleClient " << *client;
        HttpSession::ptr session(new HttpSession(client));
        do
        {
            // 接收HTTP请求
            auto req = session->recvRequest();
            if (!req)
            {
                SYLAR_LOG_DEBUG(g_logger) << "recv http request fail, errno="
                                          << errno << " errstr=" << strerror(errno)
                                          << " cliet:" << *client << " keep_alive=" << m_isKeepalive;
                break;
            }
            // 响应生成与分发​
            HttpResponse::ptr rsp(new HttpResponse(req->getVersion(), req->isClose() || !m_isKeepalive));
            rsp->setHeader("Server", getName());
            m_dispatch->handle(req, rsp, session);
            // 发送
            session->sendResponse(rsp);

        if(!m_isKeepalive || req->isClose()){
            // std::cout << "connect: " << m_isKeepalive << " close: " << req->isClose() << std::endl;
            SYLAR_LOG_DEBUG(g_logger) << "short connection, closing";
            break;
        }

        } while (true);
        session->close();
    }

}