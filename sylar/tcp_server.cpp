#include "tcp_server.h"
#include "config.h"
#include "log.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

static ConfigVar<uint64_t>::ptr g_tcp_server_read_timeout =
    Config::Lookup("tcp_server.read_timeout", (uint64_t)(60 * 1000 * 2), "tcp server read timeout");

// 默认 backlog = 65535，以便在短连接/高并发压测下减少 SYN 队列溢出
static ConfigVar<int>::ptr g_tcp_server_backlog =
    Config::Lookup("tcp_server.backlog", 65535, "tcp server listen backlog");

TcpServer::TcpServer(IOManager *worker, IOManager *io_worker, IOManager *accept_worker)
    : m_worker(worker), m_ioWorker(io_worker), m_acceptWorker(accept_worker), m_recvTimeout(g_tcp_server_read_timeout->getValue()), m_name("sylar/1.0.0"), m_type("tcp"), m_isStop(true)
{
}

TcpServer::~TcpServer()
{
    for (auto &i : m_socks)
    {
        i->close();
    }
    m_socks.clear();
}

void TcpServer::setConf(const TcpServerConf &v)
{
    m_conf.reset(new TcpServerConf(v));
}

bool TcpServer::bind(Address::ptr addr, bool ssl)
{
    std::vector<Address::ptr> addrs;
    std::vector<Address::ptr> fails;
    addrs.push_back(addr);
    return bind(addrs, fails, ssl);
}

bool TcpServer::bind(std::vector<Address::ptr> &addrs, std::vector<Address::ptr> &fails, bool ssl)
{
    m_ssl = ssl;
    for (auto &addr : addrs)
    {
        Socket::ptr sock = ssl ? SSLSocket::CreateTCP(addr) : Socket::CreateTCP(addr);
        if (!sock->bind(addr))
        {
            // 绑定失败
            SYLAR_LOG_ERROR(g_logger) << "bind fail errno="
                                      << errno << " errstr=" << strerror(errno)
                                      << " addr=[" << addr->toString() << "]";
            fails.push_back(addr);
            continue;
        }
        if (!sock->listen(g_tcp_server_backlog->getValue()))
        {
            // 开启监听失败
            SYLAR_LOG_ERROR(g_logger) << "listen fail errno="
                                      << errno << " errstr=" << strerror(errno)
                                      << " addr=[" << addr->toString() << "]";
            fails.push_back(addr);
            continue;
        }
        m_socks.push_back(sock);
    }
    if (!fails.empty())
    {
        // 存在失败bind/listen
        m_socks.clear();
        return false;
    }
    for (auto &sock : m_socks)
    {
        // 打印信息
        SYLAR_LOG_INFO(g_logger) << "type=" << m_type
                                 << " name=" << m_name
                                 << " ssl=" << m_ssl
                                 << " server bind success: " << *sock;
    }
    return true;
}

void TcpServer::startAccept(Socket::ptr sock)
{
    while (!m_isStop)
    {
        Socket::ptr client = sock->accept();
        if (client)
        {
            // 成功连接
            client->setRecvTimeout(m_recvTimeout);
            // 分配处理client协程
            m_ioWorker->schedule(std::bind(&TcpServer::handleClient, shared_from_this(), client));
        }
        else
        {
            SYLAR_LOG_ERROR(g_logger) << "accept errno=" << errno
                                      << " errstr=" << strerror(errno);
        }
    }
}

bool TcpServer::start()
{
    // 开启时进行一次接收
    if (!m_isStop)
    {
        // 之前已经开启过了
        return true;
    }
    m_isStop = false;
    for (auto &sock : m_socks)
    {
        // 遍历sock的接收client
        m_acceptWorker->schedule(std::bind(&TcpServer::startAccept, shared_from_this(), sock));
    }
    return true;
}

void TcpServer::stop()
{
    m_isStop = true;
    auto self = shared_from_this();
    m_acceptWorker->schedule([this, self]()
                             {
        // 传入self时为了增加引用计数
        for(auto &sock:m_socks){
            sock->cancelAll();
            sock->close();
        }
        m_socks.clear(); });
}

void TcpServer::handleClient(Socket::ptr client)
{
    SYLAR_LOG_INFO(g_logger) << "handleClient: " << *client;
}

/**
 * @brief 加载 SSL 证书
 * @details 遍历所有 SSLSocket 并加载证书
 */
bool TcpServer::loadCertificates(const std::string &cert_file, const std::string &key_file)
{
    for (auto &i : m_socks)
    {
        // 尝试转换为 SSLSocket
        auto ssl_socket = std::dynamic_pointer_cast<SSLSocket>(i);
        if (ssl_socket)
        {
            if (!ssl_socket->loadCertificates(cert_file, key_file))
            {
                return false;
            }
        }
    }
    return true;
}

std::string TcpServer::toString(const std::string &prefix)
{
    std::stringstream ss;
    ss << prefix << "[typr = " << m_type
       << " name = " << m_name << " ssl=" << m_ssl
       << " io_worker = " << (m_ioWorker ? m_ioWorker->getName() : "")
       << " accept = " << (m_acceptWorker ? m_acceptWorker->getName() : "")
       << " recv_timeout = " << m_recvTimeout << " ]" << std::endl;
    std::string pfx = prefix.empty() ? "    " : prefix;
    for (auto &sock : m_socks)
    {
        ss << pfx << pfx << *sock << std::endl;
    }
    return ss.str();
}