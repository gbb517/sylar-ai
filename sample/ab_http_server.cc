#include "sylar/sylar.h"

Logger::ptr g_logger = SYLAR_LOG_ROOT();
IOManager::ptr worker;

void run(){
    g_logger->setLevel(LogLevel::INFO);
    Address::ptr addr = Address::LookupAnyIPAddress("0.0.0.0:8020");
    if(!addr){
        SYLAR_LOG_ERROR(g_logger) << "get address error";
        return;
    }

    http::HttpServer::ptr http_server(new http::HttpServer(true, IOManager::GetThis(), worker.get()));
    // http::HttpServer::ptr http_server(new http::HttpServer());
    while(!http_server->bind(addr)){
        SYLAR_LOG_ERROR(g_logger) << "bind " << *addr << " fail";
        sleep(1);
    }
    // auto sd = http_server->getServletDispatch();
    // g_logger->addAppender(LogAppender::ptr(new FileLogAppender("mylog.log")));
    // sd->addServlet("/", [](http::HttpRequest::ptr req,
    //         http::HttpResponse::ptr rsp,
    //         http::HttpSession::ptr session){
    //     SYLAR_LOG_INFO(g_logger) << "Received request!";
    //     rsp->setBody("Hello Sylar");
    //     return 0;
    // });

    http_server->start();
}

int main(){
    IOManager iom(1); // 一个线程
    worker.reset(new IOManager(8, false));
    iom.schedule(run);
    return 0;
}