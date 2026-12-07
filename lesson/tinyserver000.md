# Tiny Server 000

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
    return 0;
}
```

以上已经准备好了:

1. server socket
2. epoll
3. unix socket

接下来加上资源回收

## resetSoketResource

```cpp
void Base::resetSoketResource() {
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
```

## 总结

本章已经支持 `setupAll` 来创建服务端口号, 将准备工作做好了, 接下来就可以进入使用epoll 事件统一收发能力, 将相关业务都聚合在一起处理.
