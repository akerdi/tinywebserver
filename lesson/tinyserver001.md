# Tiny Server

实现一个基于epoll 的Server.

上一章我们准备好了(服务端socket/epoll/socket_pair 等)基础元素, 这章我们加上信号处理, 再加上epoll I/O 复用技术, 统一接收事件消息.

## 添加信号处理

```cpp
int WebServer::setupAll(int port) {
    int ret_code = Base::setupAll(port);
    if (ret_code < 0) {
        return ret_code;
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
```

## EventLoop

EventLoop 中主要关注不断轮询是否stop_server, 然后通过 epoll_wait 接收事件, 更新 stop_server / timeout 和接收 SIGALRM / SIGTERM 信号

```cpp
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
```


上面看到工作原理很直白, 就是接收事件, 然后

1. 判别错误
2. 轮询所有事件
    - 判别是否对端关闭
    - 服务端握手完成事件
    - EPOLLIN(客户端 / 设置的信号)
    - EPOLLOUT
3. timeout 事件处置

由于上边我们执行了 `alarm(TIMESLOT)`(setupAll 方法中), 那么他会在时间到期时回调到已经配置的方法中:

```cpp
void WebServer::sig_handler(int sig) {
    int saved_errno = errno, msg = sig;
    send(u_unixfd[1], (const void*)&msg, 1, 0);
    errno = saved_errno;
}
```

这个回调只做了一件事, 就是直接使用 `u_unixfd[1]` 来发送回调回来的事件code.

`u_unixfd[0]` 和 `u_unixfd[1]` 这一对pairFd, 用来发送和接收信息. 而unixFd[0] 又是注册进epoll中的, 所以数据最终都是流向eventLoop 集中处理.

dealwithsignal 中, 我们知道来源sockfd 就是 `u_unixfd[0]`, 也就是信号接收器, 那么依次判别接收到的字符, 是否是对应的 SIGALRM 还是 SIGTERM 来对 timeout / stop_server 进行设置:

```cpp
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
```

![tinyserver](../.assets/tinyserver.png)

当上方执行后, 变量 timeout / stop_server 对应变更. 当timeout 发生(SIGALRM), 则执行过期动作处理.

当前服务可以实现timeout 的事件处理, 同时外部执行 **kill `pid ${server_name}`** 时, 接收到 SIGTERM 信号, 执行服务关闭任务.

<!-- (../.assets/tinyserver.svg) -->

[代码](../.assets/tinyserver/webserver/werbserver.cpp)
