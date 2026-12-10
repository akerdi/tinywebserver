#include "Poller.h"

#include "Channel.h"

Poller::Poller(EventLoop* loop):ownerLoop_(loop) {

}

bool Poller::hasChannel(Channel* channel) const {
    auto it = channels_.find(channel->fd());
    if (it != channels_.end() && channel == it->second ) return true;

    return false;
}

