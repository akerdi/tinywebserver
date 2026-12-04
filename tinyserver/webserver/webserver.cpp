#include "webserver.h"

#include <sys/socket.h>
#include <stdio.h>
#include <netinet/in.h>
#include <sys/epoll.h>
#include <signal.h>
#include <errno.h>
#include <iostream>
#include <string.h>

#include "helpers.h"

WebServer::WebServer() {}

WebServer::~WebServer() {
    std::cout << "WebServer::~WebServer()" << std::endl;
}

int WebServer::setupAll(int port) {
    // 1. server socket
    int serverfd = socketListen(port);
    if (serverfd < 0) {
        return -1;
    }
    // 服务端fd 设置为nonblock
    int ret = Helpers::setnonblock(serverfd);
    if (ret != 0) {
        perror("socketListen - set socket nonblock");
        close(serverfd);
        return -6;
    }
    m_serverfd = serverfd;
    // 2. epoll init
    int epollfd = epollInit();
    if (epollfd < 0) {
        return -1;
    }
    u_epollfd = m_epollfd = epollfd;
    // 3. server socket 加到epoll 中
    ret = epollAddfd(epollfd, serverfd);
    if (ret < 0) {
        perror("setupAll - epollAddfd server socket");
        return -1;
    }
    // 4. 申请socketpair, 线程间通信
    ret = unixSocketInit(u_unixfd);
    if (ret != 0) {
        perror("setupAll - process socket pair");
        return -1;
    }
    // 5. 线程间通信收信端加到epoll 中
    ret =  epollAddfd(epollfd, u_unixfd[0]);
    if (ret < 0) {
        perror("setupAll - epollAddfd socket pair");
        return -1;
    }
    // 6. 线程间通信发信端设置为nonblock
    ret = Helpers::setnonblock(u_unixfd[1]);
    if (ret != 0) {
        perror("setupAll  - set socket nonblock");
        return -1;
    }
    // 7. 设置信号
    // SIGPIPE: 忽略
    // SIGALRM: 接收
    // SIGTERM: 接收
    addsig(SIGPIPE, SIG_IGN);
    addsig(SIGALRM, sig_handler, false);
    addsig(SIGTERM, sig_handler, false);
    // 8. 发出一次alarm
    alarm(TIMESLOT);

    return 0;
}


int WebServer::dealwithsignal(bool& timeout, bool& stop_server) {
    char msg[512];
    int n = recv(u_unixfd[0], msg, sizeof(msg)-1, 0);
    if (n < 0) {
        return -1;
    }
    for (int i = 0; i < n; i++) {
        switch (msg[i]) {
            case SIGALRM: {
                timeout = true;
                break;
            }
            case SIGTERM: {
                stop_server = true;
                break;
            }
        }
    }
    return 0;
}
int WebServer::dealwithconnection() {
    return 0;
}
int WebServer::dealwithtimer(int sockfd) {
    return 0;
}
int WebServer::dealwithread(int sockfd) {
    return 0;
}
int WebServer::dealwithwrite(int sockfd) {
    return 0;
}

void WebServer::eventLoop() {
    bool stop_server = false;
    bool timeout = false;
    epoll_event events[MAX_EVENT_NUMBER];
    while (!stop_server) {
        int n = epoll_wait(m_epollfd, events, MAX_EVENT_NUMBER, -1);
        if (n < 0) {
            // SIGALRM 打断阻塞的系统调用, errno 则为EINTR
            // 这里首先先判别非EINTR 情况, 证明确实是大的错误
            if (errno == EINTR) continue;
            break;
        }
        for (int i = 0; i < n; i++) {
            int sockfd = events[i].data.fd;
            // 判断是否对端关闭了
            if (m_serverfd == sockfd) {
                dealwithconnection();
            } else if (events[i].events & (EPOLLERR | EPOLLHUP | EPOLLRDHUP)) {
                dealwithtimer(sockfd);
            } else if (events[i].events & EPOLLIN) {
                if (sockfd == u_unixfd[0]) {
                    if (dealwithsignal(timeout, stop_server) != 0) {
                        std::cerr << "deal signal falure!" << std::endl;
                    }
                } else {
                    dealwithread(sockfd);
                }
            } else if (events[i].events & EPOLLOUT) {
                dealwithwrite(sockfd);
            }
        }
        if (timeout) {
            timer_handler();
            timeout = false;
        }
    }
    // 重置所有socket 资源
    resetSoketResource();
}

void WebServer::resetSoketResource() {
    // 1. 停止信号监听或阻塞信号
    sigset_t mask;
    sigfillset(&mask);
    sigprocmask(SIG_BLOCK, &mask, nullptr);
    // 2. 清理所有活跃的客户端连接
    // TODO
    // users_timer 全部清理(close)
    // 3. 清理socketpair(unix pipe)
    if (u_unixfd[0] != -1) {
        close(u_unixfd[0]);
        u_unixfd[0] = -1;
    }
    if (u_unixfd[1] != -1) {
        close(u_unixfd[1]);
        u_unixfd[1] = -1;
    }
    // 4. 关闭serverfd
    if (m_serverfd != -1) {
        close(m_serverfd);
        m_serverfd = -1;
    }
    // 5. 关闭epoll 句柄
    if (m_epollfd != -1) {
        close(m_epollfd);
        m_epollfd = -1;
    }
}

int WebServer::socketListen(int port) {
    // 启用IPv4: AF_INET
    // 启用TCP: SOCK_STREAM
    // 0 为默认保留参数
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd == -1) {
        perror("socketListen - socket");
        return -1;
    }
    int ret;
    // 设置socket close()行为:
    // 当发送缓冲区里还有未发送完数据时
    // linger 决定了close 是否立即返回; 还是在后台尝试发送
    ret = Helpers::setSocketLinger(sockfd, true);
    if (ret != 0) {
        perror("socketListen - setsockopt SO_LINGER");
        close(sockfd);
        return -2;
    }
    // 设置socket 重启(服务重启), 申请重复使用port 而不是报错
    ret = Helpers::setSocketReuseaddr(sockfd);
    if (ret != 0) {
        perror("socketListen - setsockopt SO_REUSEADDR");
        close(sockfd);
        return -3;
    }

    // 开始绑定socket
    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    ret = bind(sockfd, (struct sockaddr*)&address, sizeof(address));
    if (ret != 0) {
        perror("socketListen - bind");
        close(sockfd);
        return -4;
    }
    // 开启listen
    ret = listen(sockfd, 5);
    if (ret != 0) {
        perror("socketListen - listen");
        close(sockfd);
        return -5;
    }
    return sockfd;
}

int WebServer::epollInit() {
    int epollfd = epoll_create1(0);
    if (epollfd == -1) {
        perror("epoll_create1");
        return -1;
    }
    return epollfd;
}

int WebServer::epollAddfd(int epollfd, int dstfd) {
    epoll_event event;
    event.data.fd = dstfd;
    event.events = EPOLLIN | EPOLLRDHUP | EPOLLERR;
    return epoll_ctl(epollfd, EPOLL_CTL_ADD, dstfd, &event);
}

int WebServer::unixSocketInit(int (&pairFd)[2]) {
    int ret = socketpair(AF_UNIX, SOCK_STREAM, 0,pairFd);
    return ret;
}

int WebServer::addsig(int sig, void(*handler)(int), bool restart) {
    struct sigaction sa{};
    sa.sa_handler = handler;
    // 屏蔽所有信号(sa 初始化为, 所以sa.sa_mask 也是为空)
    sigfillset(&sa.sa_mask);

    if (restart) {
        // SA_RESTART: 当信号处理函数返回后,
        // 之前被该信号打断的**系统调用**自动恢复, 还是返回错误
        // 如read/recv/accept等
        sa.sa_flags |= SA_RESTART;
    }
    int ret = sigaction(sig, &sa, NULL);
    return ret;
}

void WebServer::sig_handler(int sig) {
    int saved_errno = errno, msg = sig;
    send(u_unixfd[1], (const void*)&msg, 1, 0);
    errno = saved_errno;
}

void WebServer::timer_handler() {
    alarm(TIMESLOT);
}


int WebServer::u_unixfd[2] = {};
int WebServer::u_epollfd = -1;
