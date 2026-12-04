# Tiny Server

实现一个基于epoll 的Server.

## 生成服务器socket

```cpp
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
```

## 创建epoll && epoll add serverfd

创建epoll后, 将服务端fd 加到epoll_event 中, 并且设置内容为EPOLLIN:

```cpp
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
```

## 信号通知socket 通信功能

创建一个信号通知辅助通信的socketpair, 它接受`int (&pair)[2]`, 一个用于发送一个用于接收:

当 `SIGALRM` 回调 -> `send(pair[1], ...)` -> `epoll_wait` 返回 -1/EINTR -> \
continue -> 下一次 epoll_wait 报告 `pair[0]` -> dealwithsignal() 接收到信息:

```cpp
int WebServer::unixSocketInit(int (&pairFd)[2]) {
    int ret = socketpair(AF_UNIX, SOCK_STREAM, 0,pairFd);
    return ret;
}
```

## 组合创建serverFd 和epollFd 和socketPair

```cpp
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
```

以上已经准备好了:

1. server socket
2. unix socket
3. SIGALRM

接下来就是制作事件循环, 依靠事件循环来通知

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

<!-- (../.assets/tinyserver.svg) -->

[代码](../.assets/tinyserver/)
