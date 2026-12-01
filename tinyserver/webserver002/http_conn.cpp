#include "http_conn.h"

#include <sys/socket.h>
#include <iostream>
#include "webserver.h"
#include <sys/epoll.h>
#include "helpers.h"

void http_modfd(int epollfd, int sockfd, int ev) {
    epoll_event event{};
    event.data.fd = sockfd;
    event.events = ev | EPOLLONESHOT | EPOLLRDHUP;
    epoll_ctl(epollfd, EPOLL_CTL_MOD, sockfd, &event);
}
void http_addfd(int epollfd, int sockfd, bool one_shot) {
    // 设置客户端socket 为非阻塞
    Helpers::setnonblock(sockfd);

    epoll_event event{};
    event.data.fd = sockfd;
    event.events = EPOLLIN | EPOLLRDHUP;
    if (one_shot) event.events |= EPOLLONESHOT;
    if (epoll_ctl(epollfd, EPOLL_CTL_ADD, sockfd, &event) < 0) {
        perror("client epoll_ctl add fail!");
    }
}

void http_conn::init(int sockfd) {
    m_sockfd = sockfd;
    http_addfd(WebServer::u_epollfd, sockfd, true);
}

bool http_conn::read() {
    static const int buffer_size = 1024;
    char buffer[buffer_size];
    receiveStr.clear();
    int n = recv(m_sockfd, buffer, buffer_size, 0);
    if (n > 0) {
        receiveStr.append(buffer);
        return true;
    }
    return false;
}

void http_conn::process() {
    std::cout << "http_conn::process( - sockfd: " << m_sockfd << ") - recive: " << receiveStr << std::endl;

    responseStr = "HTTP/1.1 200 OK\r\n";
    if (receiveStr.find("") != std::string::npos) {
        responseStr += "Connection: keep-alive\r\n";
    } else {
        responseStr += "Connection: close\r\n";
    }
    responseStr +=
        "Content-Length: 49\r\n"
        "\r\n"
        "<html><body><h1>Hello, Ahuang!</h1></body></html>";
    http_modfd(WebServer::u_epollfd, m_sockfd, EPOLLOUT);
}
bool http_conn::write() {
    // mock 一次写完
    int n = send(m_sockfd, responseStr.data(), responseStr.length(), 0);
    if (n > 0) {
        http_modfd(WebServer::u_epollfd, m_sockfd, EPOLLIN);
        return true;
    }
    return false;
}
