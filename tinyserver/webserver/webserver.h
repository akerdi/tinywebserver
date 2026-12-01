#ifndef WEBSERVER_H
#define WEBSERVER_H

const int MAX_EVENT_NUMBER = 10000;
const int TIMESLOT = 5;

class WebServer {
public:
    WebServer();
    virtual ~WebServer();

    virtual int setupAll(int port=18000);
    void eventLoop();
    void resetSoketResource();

protected:
    // 服务方法
    int socketListen(int port=18000);
    // 生成 epoll
    int epollInit();
    /**
     * pairFd: int[2]
     */
    int unixSocketInit(int (&pairFd)[2]);
    /**
     * 处理SIGALRM 回调:
     * 1. 依次查看/整理http 超时对象
     * 2. 重新发送下一次SIGALRM
     */
    virtual void timer_handler();

    virtual int dealwithconnection();
    virtual int dealwithsignal(bool& timeout, bool& stop_server);
    virtual int dealwithtimer(int sockfd);
    virtual int dealwithread(int sockfd);
    virtual int dealwithwrite(int sockfd);
    

public:
    /**
     * epoll 中增加fd 的event
     * EPOLL_CTL_ADD: EPOLLIN | EPOLLRDHUP | EPOLLERR
     */
    int epollAddfd(int epollfd, int dstfd);\
    /**
     * 添加SIGNAL便捷方法
     * 目前添加有SIGNAL:
     * 1. SIGPIPE / 2. SIGALRM / 3. SIGTERM
     */
    int addsig(int sig, void(*handler)(int), bool restart=true);
    /**
     * 收到signal 的回调
     */
    static void sig_handler(int sig);

protected:
    int m_serverfd;
    int m_epollfd;

public:
    static int u_unixfd[2];
    static int u_epollfd;
};

#endif
