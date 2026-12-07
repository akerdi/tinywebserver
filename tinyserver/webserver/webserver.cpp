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
    int ret_code = Base::setupAll(port);
    if (ret_code < 0) {
        return ret_code;
    }
    setupSignal();

    return 0;
}

void WebServer::setupSignal() {
    // 7. 设置信号
    // SIGPIPE: 忽略
    // SIGALRM: 接收
    // SIGTERM: 接收
    addsig(SIGPIPE, SIG_IGN);
    addsig(SIGALRM, sig_handler, false);
    addsig(SIGTERM, sig_handler, false);
    // 8. 发出一次alarm
    alarm(TIMESLOT);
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
