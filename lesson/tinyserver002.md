# Tiny Server 002

上一节中, 我们实现了server socket listen 监听, 同时也实现了事件循环服务EventLoop.

这一节中, 我们将实现一个链表来记录客户端连接上来的数据, 并且给定一个时间进行排序. alarm 到期时, 会去检查, 销毁那些过期的客户端连接.

## sort_timer_lst

```cpp
class timer_item {
public:
    timer_item():prev(NULL), next(NULL) {}

public:
    time_t expire;
    void(*cb_func)(client_data*);
    client_data* user_data;
    timer_item *prev, *next;
};

class sort_timer_lst {
public:
    sort_timer_lst();
    ~sort_timer_lst();

    void add_timer(timer_item* timer);
    void adjust_timer(timer_item* timer);
    void del_timer(timer_item* timer);
    void tick();

private:
    void add_timer(timer_item* timer, timer_item* lst_head);

    timer_item* head;
    timer_item* tail;
};
```

时间链表 `sort_timer_lst` 对外暴露 `void(*add_timer)(timer_item*)` 接口用于添加新的时间对象.

另外 `void(*tick)()` 方法用于外部alarm 通知进来更新时间链表的方法.

## WebServer001

子类WebServer001 derived Webserver, 重写子类需要用到的方法.

```cpp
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
        std::cout << "kkkkkkkkk" << std::endl;
        timer->cb_func(timer->user_data);
        m_timer_lst.del_timer(timer);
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
    timer->expire = t + 3 * TIMESLOT;
    timer->user_data = &users_timer[fd];

    users_timer[fd].sockfd = fd;
    users_timer[fd].address = address;
    users_timer[fd].timer = timer;

    m_timer_lst.add_timer(timer);
    u_user_count++;
    std::cout << "new client(total: " << u_user_count << "), fd: " << fd << std::endl;
}

void WebServer001::cb_func(client_data* user_data) {
    epoll_ctl(u_epollfd, EPOLL_CTL_DEL, user_data->sockfd, NULL);
    close(user_data->sockfd);
    u_user_count--;
}

int WebServer001::u_epollfd = -1;
int WebServer001::u_user_count = 0;
```

WebServer001 继承WebServer, 上面代码实现了新的用户accept进来后, 加入到时间链表中. 接着不断的alarm 是sort_timer_lst 不断执行tick 函数, 判别当前链表的对象是否过期(关闭).
