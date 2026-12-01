#include "http_conn2.h"
#include "webserver.h"

#include <iostream>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <string.h>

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
