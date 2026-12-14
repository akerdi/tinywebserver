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




/**
 * Channel 确实不只是“管理 fd”那么简单。它叫 Channel（通道），而非 FdHandler，是因为它在 muduo 的 Reactor 模型中扮演的是事件传输与分发的“管道”角色，而非一个被动的句柄包装器。
 *
 * 为什么叫“通道”？
从词源和计算机网络语境来看，Channel 的核心含义是“传递某物的媒介或途径”。在 muduo 中，这个“某物”就是 I/O 事件。

Poller（如 EpollPoller）负责从内核“取回”哪些 fd 发生了事件，但它并不直接处理这些事件。Channel 是事件从 Poller 流向用户回调的必经之路：

注册通道：你通过 Channel 的 enableReading() 等方法，把 fd 和感兴趣的事件“送入” Poller。

事件回传：Poller 检测到事件后，将活跃的 Channel 指针返回给 EventLoop。

分发出口：EventLoop 调用 Channel::handleEvent()，Channel 再根据实际发生的事件（revents_），调用预先绑定好的 readCallback_、writeCallback_ 等。

因此，Channel 是连接底层 I/O 复用机制（Poller）与上层业务逻辑（TcpConnection、Acceptor 等）的双向通道：配置事件往下走，触发回调往上走。muduo 的注释也明确称之为 “A selectable I/O channel”。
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
