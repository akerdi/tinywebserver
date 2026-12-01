#include "webserver001.h"

#include <netinet/in.h>
#include <errno.h>
#include <stdio.h>
#include <sys/epoll.h>
#include <unistd.h>
#include <time.h>
#include <iostream>

int WebServer001::setupAll(int port) {
    WebServer::setupAll(port);
    WebServer001::u_epollfd = m_epollfd;
    return 0;
}

int WebServer001::dealwithconnection() {
    struct sockaddr_in address;
    socklen_t len = sizeof(address);
    int clientFd = accept(m_serverfd, (struct sockaddr*)&address, &len);
    if (clientFd < 0) {
        if (errno == EWOULDBLOCK || errno == EAGAIN) {
            return 0;
        }
        perror("dealwithconnection - accept");
        return -1;
    }
    add_timer(clientFd, address);
    return 0;
}
int WebServer001::dealwithsignal(bool& timeout, bool& stop_server) {
    return WebServer::dealwithsignal(timeout, stop_server);
}
int WebServer001::dealwithtimer(int sockfd) {
    timer_item* timer = users_timer[sockfd].timer;
    if (timer) {
        std::cout << "dealwithtimer - timer" << std::endl;
        timer->cb_func(timer->user_data);
        m_timer_lst.deal_timer(timer);
    }
    return 0;
}
int WebServer001::dealwithread(int sockfd) {
    return 0;
}
int WebServer001::dealwithwrite(int sockfd) {
    return 0;
}

//////////////////////////////////////////////
//

void WebServer001::timer_handler() {
    m_timer_lst.tick();
    WebServer::timer_handler();
}

void WebServer001::add_timer(int fd, sockaddr_in& address) {
    timer_item* timer = new timer_item;
    timer->cb_func = cb_func;
    time_t t = time(NULL);
    timer->expire = t + 1*TIMESLOT;
    timer->user_data = &users_timer[fd];

    users_timer[fd].sockfd = fd;
    users_timer[fd].address = address;
    users_timer[fd].timer = timer;

    m_timer_lst.add_timer(timer);
    u_user_count++;
    std::cout << "WebServer001 - add_timer new client(total: " << u_user_count << "), fd: " << fd << std::endl;
}
void WebServer001::adjust_timer(int fd) {
    timer_item* timer = users_timer[fd].timer;
    if (timer) {
        time_t t = time(NULL);
        timer->expire = t + 1*TIMESLOT;
        m_timer_lst.adjust_timer(timer);
        std::cout << "WebServer001 - adjust_timer: " << timer->user_data->sockfd << std::endl;
    }
}
void WebServer001::deal_timer(int fd) {
    timer_item* timer = users_timer[fd].timer;
    if (timer) {
        timer->cb_func(timer->user_data);
        m_timer_lst.deal_timer(timer);
        std::cout << "WebServer001 - deal_timer: " << timer->user_data->sockfd << std::endl;
    }
}

void WebServer001::cb_func(client_data* user_data) {
    epoll_ctl(u_epollfd, EPOLL_CTL_DEL, user_data->sockfd, NULL);
    close(user_data->sockfd);

    u_user_count--;
    std::cout << "epoll del sockfd(also close it): " << user_data->sockfd << std::endl;
}

int WebServer001::u_epollfd = -1;
int WebServer001::u_user_count = 0;
