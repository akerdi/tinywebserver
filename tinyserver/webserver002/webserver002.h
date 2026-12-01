#ifndef WebSERVER002_H
#define WebSERVER002_H

#include "webserver001.h"

#include "threadpool.h"

template<class T, class U = threadpool<T>>
class WebServer002: public WebServer001 {
public:
    WebServer002();
    ~WebServer002();

    void add_timer(int fd, sockaddr_in& address) override;

    int dealwithread(int sockfd) override;
    int dealwithwrite(int sockfd) override;
private:
    U m_pool;
    T* m_users;
};

#endif
