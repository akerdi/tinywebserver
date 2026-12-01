#include "webserver002.h"

template<class T, class U>
WebServer002<T, U>::WebServer002() {
    m_users = new T[MAX_FD];
}

template<class T, class U>
WebServer002<T, U>::~WebServer002() {
    delete[] m_users;
    std::cout << "WebServer002::~WebServer002()" << std::endl;
}

template<class T, class U>
int WebServer002<T, U>::dealwithread(int sockfd) {
    timer_item* timer = users_timer[sockfd].timer;
    if (m_users[sockfd].read()) {
        adjust_timer(sockfd);
        m_pool.append(m_users+sockfd);
    } else {
        deal_timer(sockfd);

    }
    return 0;
}
template<class T, class U>
int WebServer002<T, U>::dealwithwrite(int sockfd) {
    timer_item* timer = users_timer[sockfd].timer;
    if (m_users[sockfd].write()) {
        adjust_timer(sockfd);
    } else {
        deal_timer(sockfd);
    }
    return 0;
}

template<class T, class U>
void WebServer002<T, U>::add_timer(int fd, sockaddr_in& address) {
    m_users[fd].init(fd);
    WebServer001::add_timer(fd, address);
}
