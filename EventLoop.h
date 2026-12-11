#pragma once

#include "noncopyable.h"
#include "Timestamp.h"
#include "CurrentThread.h"

#include <vector>
#include <atomic>
#include <memory>
#include <mutex>
#include <functional>

class Channel;
class Poller;
class EventLoop: noncopyable {
public:
    using Functor = std::function<void()>;

    EventLoop();
    ~EventLoop();

    void loop();

    void quit();

    Timestamp pollReturnTime() const { return pollReturnTime_; }
    // 在当前loop 中执行cb
    void runInLoop(Functor cb);
    // 把cb 放入队列中, 唤醒loop 所在的线程, 执行cb
    void queueInLoop(Functor cb);
    // 唤醒loop所在的线程
    void wakeup();

    // EventLoop => Poller方法
    void updateChannel(Channel* c);
    void removeChannel(Channel* c);
    bool hasChannel(Channel* c);

    bool isInLoopThread() const { return threadId_ == CurrentThread::tid(); }

private:
    void handleRead();
    void doPendingFunctors();

    using ChannelList = std::vector<Channel*>;

    //
    std::atomic_bool looping_;
    std::atomic_bool quit_;



    const pid_t threadId_;
    // poller 返回发生事件的channels 的时间点
    Timestamp pollReturnTime_;
    std::unique_ptr<Poller> poller_;

    // 主要作用, 当mainloop 获取一个新用户的channel, 通过轮询算法选择一个subLoop
    int wakeupFd_;
    std::unique_ptr<Channel> wakeupChannel_;

    ChannelList activeChannels_;

    // 表示当前loop 是否有需要执行的回调操作
    std::atomic_bool callingPendingFunctors_;
    // 存储loop 需要执行的所有的回调操作
    std::vector<Functor> pendingFunctors_;
    // 互斥锁, 用来保护上面vector 的线程安全操作
    std::mutex mutex_;
};
