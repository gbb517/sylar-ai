#include "sylar/sylar.h"

Logger::ptr g_logger = SYLAR_LOG_NAME("g_logger");
IOManager::ptr worker;

void run()
{
    // 降低日志级别，避免压测时 I/O 开销放大
    g_logger->setLevel(LogLevel::WARN);
    Address::ptr addr = Address::LookupAnyIPAddress("0.0.0.0:8020");
    if (!addr)
    {
        SYLAR_LOG_ERROR(g_logger) << "get address error";
        return;
    }

    http::HttpServer::ptr http_server(new http::HttpServer(true, IOManager::GetThis(), worker.get()));
    while (!http_server->bind(addr))
    {
        SYLAR_LOG_ERROR(g_logger) << "bind " << *addr << " fail";
        sleep(1);
    }
    auto sd = http_server->getServletDispatch();
    g_logger->addAppender(LogAppender::ptr(new FileLogAppender("mylog.log")));
    sd->addServlet("/", [](http::HttpRequest::ptr req,
                           http::HttpResponse::ptr rsp,
                           http::HttpSession::ptr session)
                   {
        SYLAR_LOG_INFO(g_logger) << "Received request!";
        rsp->setBody("Hello Sylar");
        return 0; });

    http_server->start();
}

int main()
{
    // 使用与 nginx 11 个 worker 进程等量的工作线程，便于公平对比
    const int WORKER_THREADS = 4;
    IOManager iom(4); // accept/调度线程
    worker.reset(new IOManager(WORKER_THREADS, false));
    iom.schedule(run);
    return 0;
}