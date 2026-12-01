# TinyServer 004

上一个教程中, http_conn 完整了基础的read / process / write 等方法, 但是很多错误状态都没有处理, 本章我们来实现 http_conn2 来完善上面的方法.

## http_conn2

http_conn2 继承于 http_conn, init 或其他函数调用都是可以复用的, 我们仅仅覆盖必要的方法:

### read

```cpp
bool http_conn2::read() {
    static const int buffer_size = 1024;
    char buffer[buffer_size];
    receiveStr.clear();
    int n;
    while (true) {
        n = recv(m_sockfd, buffer, buffer_size, 0);
        if (n == 0) {
            // 对端关闭
            return false;
        } else if (n < 0) {
            // eof
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return true;
            }
            // 收到信号打断, 重新处置
            // EINTR 是被打断, 而不是其他逻辑, 应该交由内部消化掉, 也就是重新去recv 或send!!!
            if (errno == EINTR) {
                continue;
            }
            // 真实错误发生
            std::cout << "error:" << strerror(errno) << std::endl;
            return false;
        }
        receiveStr.append(buffer);
    }
}
```

上面我们回去关注

1. n==0 为对端关闭的场景
2. n < 0 错误场景
    - errno==EAGAIN||errno==EWOULDBLOCK eof 缓冲区读写完全情况
    - errno==EINTR 信号打断情况
    - 真实错误情况

在read 阶段遇到 EINTR 时, 他的语义不是socket 或者epoll 事件引起, 而是外部信号导致. 所以我们会期望在read 阶段就处理掉, 再次recv 之后看最终错误码.

### process

process 函数与之前相同, 不过加了两个概念:

1. is_keep_alive 记录客户端过来的状态
2. write_count 记录写数据数量

```cpp
void http_conn2::process() {
    std::cout << "http_conn2::process( - sockfd: " << m_sockfd << ") - recive: " << receiveStr << std::endl;

    responseStr = "HTTP/1.1 200 OK\r\n";
    if (receiveStr.find("") != std::string::npos) {
        m_is_keep_alive = true;
        responseStr += "Connection: keep-alive\r\n";
    } else {
        m_is_keep_alive =false;
        responseStr += "Connection: close\r\n";
    }
    responseStr +=
        "Content-Length: 49\r\n"
        "\r\n"
        "<html><body><h1>Hello, Ahuang!</h1></body></html>";

    m_write_count = 0; // 重置写的count
    http_modfd(WebServer::u_epollfd, m_sockfd, EPOLLOUT);
}
```

### write

写和read 相同, 就是多判别send api 的状态, 不过重点是写好后, epoll 事件的状态更新:

```cpp
bool http_conn2::write() {
    // mock 一次写完
    int n = send(m_sockfd, responseStr.data()+m_write_count, responseStr.length(), 0);
    if (n > 0) {
        if ((m_write_count+n) >= responseStr.length()) {
            // mock keep-alive
            if (m_is_keep_alive) {
                http_modfd(WebServer::u_epollfd, m_sockfd, EPOLLIN);
                return true;
            }
            // 没有keep-alive - 关闭
            return false;
        } else {
            m_write_count += n;
            // 没写完 - 下一回继续写
            http_modfd(WebServer::u_epollfd, m_sockfd, EPOLLOUT);
            return true;
        }
    } else {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            http_modfd(WebServer::u_epollfd, m_sockfd, EPOLLOUT);
            return true;
        } else if (errno == EINTR) {
            // 被打断, 重新注册等下次
            http_modfd(WebServer::u_epollfd, m_sockfd, EPOLLOUT);
            return true;
        }
        // 其他是真有错误
        std::cout << "write error: " << strerror(errno) << std::endl;
        return false;
    }
}
```

return true 还是false, 用于描述当前是否继续, false 返回后, 会被直接回收epoll 事件, 关闭socket 连接.

## 总结

以上就是所有TinyServer 相关教程.

使用的话, 可以用各个模块来搭配尝试, 如:

### 服务器示例

完整的服务器示例, WebServer002 + http_conn2:

```cpp
#include "webserver002.hpp"
#include "http_conn2.h"
int startServer() {
    std::cout << "startServer" << std::endl;

    WebServer002<http_conn2> server;
    int ret = server.setupAll(18000);
    if (ret != 0) {
        std::cerr << "server setupAll error!" << std::endl;
        return -1;
    }
    server.eventLoop();
    return 0;
}
```

WebServer002 + http_conn:

```cpp
WebServer002<http_conn> server;
int ret = server.setupAll(18000);
if (ret != 0) {
    std::cerr << "server setupAll error!" << std::endl;
    return -1;
}
server.eventLoop();
```

WebServer001:

```cpp
WebServer001 server;
int ret = server.setupAll(18000);
if (ret != 0) {
    std::cerr << "server setupAll error!" << std::endl;
    return -1;
}
server.eventLoop();
```

Webserver:

```cpp
WebServer server;
int ret = server.setupAll(18000);
if (ret != 0) {
    std::cerr << "server setupAll error!" << std::endl;
    return -1;
}
server.eventLoop();
```
