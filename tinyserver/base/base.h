#ifndef BASE_H
#define BASE_H

const int MAX_EVENT_NUMBER = 10000;
const int TIMESLOT = 5;

class Base {
public:
    Base();
    virtual ~Base();

    virtual int setupAll(int port);

protected:
    // 服务方法
    int socketListen(int port);
    // 生成 epoll
    int epollInit();
    /**
     * pairFd: int[2]
     */
    int unixSocketInit(int (&pairFd)[2]);
    /**
     * 1. 设置SIGPIPE - SIG_IGN
     * 2. 设置SIGALRM - sig_handler
     * 3. 设置SIGTERM - sig_handler
     */
    void setupSignal();
    /**
     * epoll 中增加fd 的event
     * EPOLL_CTL_ADD: EPOLLIN | EPOLLRDHUP | EPOLLERR
     */
    int epollAddfd(int epollfd, int dstfd);
    /**
     * 重置内存中的状态
     * 1. signal
     * 2. socket_pair
     * 3. socket
     * 4. epoll
     */
    void resetSoketResource();
    /**
     * 添加SIGNAL便捷方法
     * 目前添加有SIGNAL:
     * 1. SIGPIPE
     * 2. SIGALRM
     * 3. SIGTERM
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
