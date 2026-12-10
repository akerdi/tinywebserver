#pragma once

#include "Poller.h"

#include <vector>
#include <sys/epoll.h>

/**
 * epoll_create
 * epoll_ctl
 * epoll_wait
 */

class EPollPoller: public Poller
{
public:
    EPollPoller(EventLoop* loop);
    ~EPollPoller() override;

    // 重写积累Poller 抽象方法
    Timestamp poll(int timeouts, ChannelList* activeChannels) override;
    void updateChannel(Channel* channel) override;
    void removeChannel(Channel* channel) override;


private:
    static const int kInitEventListSize = 16;

    // 填写活跃的链接
    void fillActiveChannels(int numEvents, ChannelList* activeChannels) const;
    void update(int operation, Channel* channel);

    using EventList = std::vector<epoll_event>;

    int epollfd_;
    EventList events_;
};

