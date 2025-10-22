#pragma once

#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>

// 当前线程是否hook
bool is_hook_enable();

// 设置当前线程的hook状态
void set_hook_enable(bool flag); 

extern "C"{

// sleep
// 让进程休眠 seconds 秒
typedef unsigned int (*sleep_fun)(unsigned int seconds);
extern sleep_fun sleep_f;   // 声明外部函数指针变量

// 休眠 usec 微秒
typedef int (*usleep_fun)(useconds_t usec);
extern usleep_fun usleep_f;

// 高精度休眠，可指定纳秒级时间（req 为请求休眠时间，rem 为剩余时间）。
typedef int (*nanosleep_fun)(const struct timespec *req, struct timespec *rem);
extern nanosleep_fun nanosleep_f;

//socket
// 创建一个套接字
typedef int (*socket_fun)(int domain, int type, int protocol);
extern socket_fun socket_f;

// 连接到目标地址addr
typedef int (*connect_fun)(int sockfd, const struct sockaddr *addr, socklen_t addrlen);
extern connect_fun connect_f;

// 接受一个连接请求（返回新 Socket FD）
typedef int (*accept_fun)(int s, struct sockaddr *addr, socklen_t *addrlen);
extern accept_fun accept_f;

// read
// 从fd 读取数据到 buf
typedef ssize_t (*read_fun)(int fd, void* buf, size_t count);
extern read_fun read_f;

// 分散读，从 fd 读取数据到多个缓冲区 iov。
typedef ssize_t (*readv_fun)(int sockfd, const struct iovec *iov, int iovcnt);
extern readv_fun readv_f;

// 从套接字接收数据，flags 指定行为
typedef ssize_t (*recv_fun)(int sockfd, void *buf, size_t len, int flags);
extern recv_fun recv_f;

// 从套接字接收数据并获取发送方地址（用于 UDP）
typedef ssize_t (*recvfrom_fun)(int sockfd, void *buf, size_t len, int flags, struct sockaddr *src_addr, socklen_t *addrlen);
extern recvfrom_fun recvfrom_f;

// 接收消息函数，多缓冲区数据和控制信息（如文件描述符）
typedef ssize_t (*recvmsg_fun)(int sockfd, struct msghdr *msg, int flags);
extern recvmsg_fun recvmsg_f;

// write
// 向 fd 写入数据
typedef ssize_t (*write_fun)(int fd, const void *buf, size_t count);
extern write_fun write_f;

// 集中写，从多个缓冲区 iov 写入数据到 fd
typedef ssize_t (*writev_fun)(int fd, const struct iovec *iov, int iovcnt);
extern writev_fun writev_f;

// 向套接字发送数据
typedef ssize_t (*send_fun)(int s, const void *msg, size_t len, int flags);
extern send_fun send_f;

// 向指定地址发送数据（用于 UDP）
typedef ssize_t (*sendto_fun)(int s, const void *msg, size_t len, int flags, const struct sockaddr *to, socklen_t tolen);
extern sendto_fun sendto_f;

// 发送消息函数
typedef ssize_t (*sendmsg_fun)(int s, const struct msghdr *msg, int flags);
extern sendmsg_fun sendmsg_f;

// 关闭fd
typedef int (*close_fun)(int fd);
extern close_fun close_f;

// 设置属性
// 控制文件描述符属性
typedef int (*fcntl_fun)(int fd, int cmd, .../* arg */);
extern fcntl_fun fcntl_f;

// io设备控制
typedef int (*ioctl_fun)(int d, unsigned long int request, ...);
extern ioctl_fun ioctl_f;

// 获取套接字选项
typedef int (*getsockopt_fun)(int sockfd, int level, int optname, void *optval, socklen_t *optlen);
extern getsockopt_fun getsockopt_f;

// 设置套接字选项
typedef int (*setsockopt_fun)(int sockfd, int level, int optname, const void *optval, socklen_t optlen);
extern setsockopt_fun setsockopt_f;

// 自定义带超时的 connect 函数
extern int connect_with_timeout(int fd, const struct sockaddr* addr, socklen_t addrlen, uint64_t timeout_ms);

}