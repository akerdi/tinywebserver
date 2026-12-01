# TinyServer 003

这篇教程主要实现网络请求的解析和返回.

目前我们以示例为主, 所以解析recv 和write 都是简单的逻辑.

## http_conn类

http_conn 类作用是实现解耦客户端相关逻辑, 所有客户端的逻辑都借由该类来实现:

```cpp
class http_conn {
public:
    http_conn() {}
    ~http_conn() {}

    void init(int sockfd);
    virtual void process();
    virtual bool read();
    virtual bool write();

private:
    int m_sockfd;
    std::string receiveStr;
    std::string responseStr;
};
```

`m_sockfd` 就是外部accept 传进来保存的客户端fd, 我们将在该类 `void(*init)(int sockfd)`中实现绑定该sockfd 至epoll 中(开启 EPOLLIN | EPOLLONESHOT).

当客户端recv 信息进来, 我们就执行http_conn::read, 当读成功后, 将任务转到后台线程池处理(`m_pool.append((http_conn*)&m_users+sockfd)`). 线程池会转去执行http_conn::process 方法, 执行成功后, 切换该event 为 EPOLLOUT | EPOLLONESHOT . 当 epoll_ctl(MOD, EPOLLOUT|ONESHOT),内核检查: 发送缓冲区空 -> 可写成立 -> 挂入就绪链表.

上面 epoll链表就绪, eventloop 即会到达EPOLLOUT 事件, 事件转到 `http_conn::write`

> EPOLLONESHOT 没有该属性, 可能会发生问题: 一个线程正在处理某个socket 的可读事件(比如读取数据并处理业务), 此时该socket 上又来了新数据, epoll 会再次触发可读事件, 进而唤醒另一个线程处理同一个socket. 这样两个线程就会同时操作同一个链接, 导致数据混乱或程序崩溃! \
> EPOLLONESHOT 带来的好处: \
> 1. 触发及禁用: 当epoll_wait 返回该socket 事件后, epoll 会立即在内部把他"屏蔽"掉 \
> 2. 保证独占: 在事件被处理完并且重新注册之前, 及时该socket 再有数据可读或可写, epoll 也不会再通知. 这样保证了任意时刻, 一个socket 只会被一个线程拥有和处理. \
> 3. 手动回复: 处理完本次事件后, 你需要调用epoll_ctl 并传入 EPOLL_CTL_MOD 来重新注册你关心的事件(如 EPOLLIN / EPOLLOUT), 让他再次进入监听状态

```
[事件循环 epoll_wait]
    -> accept
        -> http_conn::init -> EPOLLIN|ONESHOT
    -> 客户端 EPOLLIN 事件进来
        -> http_conn::read -> `recv` 读取完整内容
            -> thread_pool 线程池等待空闲线程处理 http_conn::process
        -> http_conn::process 执行完成 -> EPOLLOUT|ONESHOT
    -> 客户端 EPOLLOUT 事件进来(缓冲区空)
        -> http_conn::write -> `send`
            -> 成功 -> timeout.expire++; 失败 -> timeout
    -> tick 查看是否socket timeout过期
```

```cpp
// @-WebServer002.hpp
template<class T>
void WebServer002<T>::add_timer(int fd, sockaddr_in& address) {
    m_users[fd].init(fd);
    WebServer001::add_timer(fd, address);
}
// @-http_conn.cpp
void addfd(int epollfd, int sockfd, bool one_shot) {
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
    addfd(WebServer::u_epollfd, sockfd, true);
}
```

### read

在服务器socket 和客户端握手成功后, `WebServer001::dealwithconnection` 执行add_timer, add_timer 方法中执行附加方法: `m_users[fd].init(fd);`, 这将对应客户端socketfd 告诉对应的http_conn 对象, 就可以将该socket 注册进epoll 中了.

接着客户端传来EPOLLIN 动作, 就走进 `WebServer002<T>::dealwithread(int fd)` 中:

```cpp
// @-WebServer002.hpp
template<class T>
int WebServer002<T>::dealwithread(int sockfd) {
    timer_item* timer = users_timer[sockfd].timer;
    if (m_users[sockfd].read()) {
        adjust_timer(sockfd);
        m_pool.append(m_users+sockfd);
    } else {
        deal_timer(sockfd);
    }
    return 0;
}
// @-http_conn.cpp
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
```

1. 创建一个临时的buffer(防止多线程读写, 该内存独占)
2. recv 可能返回 >0(右值); ==0(对端关闭); <0(eof/错误等)
3. 成功读取到数据后, 将后续事物转交线程池(长时间任务)
4. 线程池排到事物处理, 执行 http_conn::process


### 线程池 - process

开线程池来执行复杂 / 大任务的事物:

```cpp
template<class T>
threadpool<T>::threadpool(int thread_number, int max_requests)
    :m_max_requests(max_requests) {
    if (thread_number <= 0 || max_requests <= 0) {
        throw std::runtime_error("threadpool");
    }
    m_threads = new pthread_t[thread_number];
    if (!m_threads) {
        throw std::runtime_error("new pthread_t");
    }
    for (int i = 0; i < thread_number; i++) {
        if (pthread_create(m_threads + i, NULL, threadpool::worker, this) != 0) {
            delete[] m_threads;
            throw std::runtime_error("pthread_create");
        }
        if (pthread_detach(m_threads[i]) != 0) {
            delete[] m_threads;
            throw std::runtime_error("pthread_detach");
        }
    }
}
template<class T>
threadpool<T>::~threadpool() {
    if (m_threads) {
        delete[] m_threads;
    }
}
template<class T>
bool threadpool<T>::append(T* request) {
    m_mutex.lock();
    if (m_workqueue.size() >= m_max_requests) {
        m_mutex.unlock();
        return false;
    }
    m_workqueue.push_back(request);
    m_mutex.unlock();

    m_sem.post();
    return true;
}
template<class T>
void* threadpool<T>::worker(void* arg) {
    threadpool<T>* that = (threadpool<T>*)arg;
    that->run();
}
template<class T>
void threadpool<T>::run() {
    while (true) {
        m_sem.wait();

        m_mutex.lock();
        if (m_workqueue.empty()) {
            m_mutex.unlock();
            continue;
        }
        T* request = m_workqueue.front();
        m_workqueue.pop_front();
        m_mutex.unlock();

        if (!request) {
            continue;
        }
        request->process();
    }
}
```

threadpool 通过创建固定的线程, 然后通过信号量执行wait 等待任务的派发. 当新的任务派发后, 通过post 来使信号量+1, 那么此时sem_wait 就能得到任务处理的权限了.

> 注意一个点, 这里的线程的 m_max_requests 就是用来防止信号量超过上限用的

回到 WebServer002<T>::dealwithread 中, 当read成功后, m_pool.append 即为线程池信号量的生产者新增一个任务, 这时就会执行执行对应客户端的 http_conn::process 方法:

```cpp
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
```

这个 http_conn::process 模拟了读取到的内容, 并且模拟了返回的数据(虽然是hardcode).

上面我们知道, EPOLLIN|ONESHOT 接收到, 就说明了该epoll event 已经挂起, 那么在process 结尾, 设置sockfd 为EPOLLOUT|ONESHOT, 同样是线程独占方式!

### write

此时接收到EPOLLOUT|ONESHOT 之后, eventloop 会因为写缓冲区为空, 立刻走到 WebServer002<T>::dealwithwrite 中, 执行 http_conn::wirte 方法, 很简单的, 直接将 http_conn::process 准备好的写数据, 执行写的动作:

```cpp
bool http_conn::write() {
    // mock 一次写完
    int n = send(m_sockfd, responseStr.data()+write_count, responseStr.length(), 0);
    if (n > 0) {
        modfd(WebServer::u_epollfd, m_sockfd, EPOLLIN);
        return true;
    }
    return false;
}
```

这里模拟一次性全部写完, 然后如果客户端
http 协议是 keep-alive, 则返回true -> timeout 也将延迟; 否则我们将返回 `Connection: close` 告知客户端去关闭. 下面 `return false` 指的是报错, 目前我们先简单实现.

## 运行后日志比对

客户端日志:

```log
$ curl -H "Connection: keep-alive" -v http://127.0.0.1:18000/a http://127.0.0.1:18000/b
*   Trying 127.0.0.1:18000...
* Connected to 127.0.0.1 (127.0.0.1) port 18000
> GET /a HTTP/1.1
> Host: 127.0.0.1:18000
> User-Agent: curl/8.5.0
> Accept: */*
> Connection: keep-alive
>
< HTTP/1.1 200 OK
< Connection: keep-alive
< Content-Length: 49
<
* Connection #0 to host 127.0.0.1 left intact
<html><body><h1>Hello, Ahuang!</h1></body></html>* Found bundle for host: 0x55c479c80b80 [serially]
* Can not multiplex, even if we wanted to
* Re-using existing connection with host 127.0.0.1
> GET /b HTTP/1.1
> Host: 127.0.0.1:18000
> User-Agent: curl/8.5.0
> Accept: */*
> Connection: keep-alive
>
< HTTP/1.1 200 OK
< Connection: keep-alive
< Content-Length: 49
<
* Connection #0 to host 127.0.0.1 left intact
<html><body><h1>Hello, Ahuang!</h1></body></html>
```

上面可以看到, 客户端请求, 带有 `keep-alive`, 于是服务端也返回 `keep-alive`, 于是curl 实现HTTP/1.1 没有关闭客户端.

服务端日志:

```log
startServer
time tick
new client(total: 1), fd: 7
time adjust: 7
http_conn::process( - sockfd: 7) - recive: GET /a HTTP/1.1
Host: 127.0.0.1:18000
User-Agent: curl/8.5.0
Accept: */*
Connection: keep-alive

t(total:
time adjust: 7
time adjust: 7
http_conn::process( - sockfd: 7) - recive: GET /b HTTP/1.1
Host: 127.0.0.1:18000
User-Agent: curl/8.5.0
Accept: */*
Connection: keep-alive

t(total:
time adjust: 7
dealwithtimer - timer
already epoll del sockfd(also close it): 7
```

上面可以看到只生成了一个socket, 当第二个请求也结束时, 接收到了 EPOLLRDHUP, 执行了 `dealwithtimer-timer`, 否则在 time tick 到达时间点后, 该socket 也会被释放.

