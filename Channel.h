#pragma once

/**
 * Channel 理解为通道, 封装类socketfd 和其感兴趣的event, 如EPOLLIN/EPOLLOUT
 * 还绑定了POLLOR 返回的具体事件
 */

#include "noncopyable.h"
#include "Timestamp.h"

#include <functional>
#include <memory>

/**
 * 理清楚  EventLoop/Channel / Poller 之间的关系   <= Reactor 模型上对应 Demultiplex
 * Channel 理解为通道, 封装了 sockfd 和其感兴趣的event, 如 EPOLLIN/EPOLLOUT
 * 还绑定了poller 返回的具体事件
 */

class EventLoop;
// class Timestamp;

class Channel: noncopyable {
public:
    using EventCallback = std::function<void()>;
    using ReadEventCallback = std::function<void(Timestamp)>;

    Channel(EventLoop* loop, int fd);
    ~Channel();
    // fd得到poller通知以后, 处理事件的
    void handleEvent(Timestamp receiveTime);

    void setReadCallback(ReadEventCallback cb) { readCallback_ = std::move(cb); }
    void setWriteCallback(EventCallback cb) { writeCallback_ = std::move(cb); }
    void setCloseCallback(EventCallback cb) { closeCallback_ = std::move(cb); }
    void setErrorCallback(EventCallback cb) { errorCallback_ = std::move(cb); }

    // 放至当channel 被手动remove掉, channel 还在执行回调操作
    void tie(const std::shared_ptr<void>&);

    int fd() const { return fd_; }
    int events() const { return events_; }
    void set_revents(int revt) { revents_ = revt; }
    bool isNoneEvent() const { return events_ == kNoneEvent; }

    // 设置fd相应的事件状态
    void enableReading() { events_ |= kReadEvent; update(); }
    void disableReading() { events_ &= ~kReadEvent; update(); }
    void enableWriting() { events_ |= kWriteEvent; update(); }
    void disableWriting() { events_ &= ~kWriteEvent; update(); }
    void disableAll() { events_ = kNoneEvent; update(); }
    bool isWriting() const { return events_ & kWriteEvent; }
    bool isReading() const { return events_ & kReadEvent; }

    int index() { return index_; }
    void set_index(int idx) { index_ = idx; }
    EventLoop* ownerLoop() { return loop_; }
    void remove();

private:
    void update();
    void handleEventWithGuard(Timestamp receiveTime);


private:

    static const int kNoneEvent;
    static const int kReadEvent;
    static const int kWriteEvent;

    EventLoop* loop_;
    const int  fd_;
    // 关心的事件(读/写)
    int events_;
    // 实际发生的事件
    int revents_; //
    int index_;

    // 用来观察自己是否还存在
    std::weak_ptr<void> tie_;
    bool tied_;

    // 因为Channel 通道里边能够获知fd 最终发生的具体的事件revents,
    // 所以他负责调用具体事件的回调操作
    ReadEventCallback readCallback_;
    EventCallback writeCallback_;
    EventCallback closeCallback_;
    EventCallback errorCallback_;
};
