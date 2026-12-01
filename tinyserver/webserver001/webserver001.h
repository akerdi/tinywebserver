#ifndef WebSERVER001_H
#define WebSERVER001_H

#include "webserver.h"
#include "lst_timer.h"
#include <iostream>

const int MAX_FD = 65536;

class WebServer001: public WebServer {
public:
    virtual ~WebServer001() {
        u_user_count = 0;
        std::cout << "WebServer001::~WebServer001()" << std::endl;
    }
    int setupAll(int port=18000);


protected:
    int dealwithconnection() override;
    int dealwithsignal(bool& timeout, bool& stop_server) override;
    int dealwithtimer(int sockfd) override;
    virtual int dealwithread(int sockfd) override;
    virtual int dealwithwrite(int sockfd) override;

    void timer_handler() override;
    /**
     * 客户端连接后, 为该客户端打上时间标签
     */
    virtual void add_timer(int fd, sockaddr_in& address);
    void adjust_timer(int fd);
    void deal_timer(int fd);

    static void cb_func(client_data* user_data);

protected:
    client_data users_timer[MAX_FD];

public:
    sort_timer_lst m_timer_lst;

    static int u_epollfd;
    static int u_user_count;

};

#endif