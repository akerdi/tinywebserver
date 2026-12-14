#pragma once

#include <vector>
#include <unordered_map>

#include "noncopyable.h"
#include "Timestamp.h"

// muduo 中多录事件分发器的核心IO复用模块

class EventLoop;
class Channel;
class Poller: noncopyable {
public:
    using ChannelList = std::vector<Channel*>;

    Poller(EventLoop* loop);
    virtual ~Poller() {};

    // 给所有IO复用保留统一的接口
    virtual Timestamp poll(int timeoutMs, ChannelList* activeChanels) = 0;
    virtual void updateChannel(Channel* channel) = 0;
    virtual void removeChannel(Channel* channel) = 0;

    // 判别参数channel 是否在当前Poller 当中
    bool hasChannel(Channel* channel) const;

    // EventLoop 可以通过该接口获取默认的IO 复用的具体实现
    static Poller* newDefaultPoller(EventLoop* loop);

protected:
    // map key-sockfd / value: sockfd 所属channel
    using ChannelMap = std::unordered_map<int, Channel*>;
    ChannelMap channels_;

private:
    EventLoop* ownerLoop_;

};

