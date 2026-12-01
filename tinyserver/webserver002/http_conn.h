#pragma once

#include <string>

class http_conn {
public:
    http_conn() {}
    ~http_conn() {}

    void init(int sockfd);
    virtual bool read();
    virtual void process();
    virtual bool write();

protected:
    int m_sockfd;
    std::string receiveStr;
    std::string responseStr;
    // 记录已经写了多少byte, 确保全部写完
};

void http_addfd(int epollfd, int sockfd, bool one_shot);
void http_modfd(int epollfd, int sockfd, int ev);
