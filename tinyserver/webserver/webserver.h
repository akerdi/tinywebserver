#ifndef WEBSERVER_H
#define WEBSERVER_H

#include "base.h"

class WebServer: public Base {
public:
    WebServer();
    virtual ~WebServer();

    virtual int setupAll(int port=18000);
    void eventLoop();

protected:
    void setupSignal();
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


};

#endif
