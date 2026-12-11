#include "EventLoop.h"
#include "Logger.h"
#include "Poller.h"
#include "Channel.h"

#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <unistd.h>
#include <fcntl.h>
#include <memory>

// 相当于线程中的 单例对象
__thread EventLoop* t_loopInThisThread = nullptr;

const int kPollTimeMs = 10000;

int createEventfd() {
    int evtfd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (evtfd < 0) {
        LOG_FATAL("eventfd error: %d\n", errno);
    }
    return evtfd;
}


EventLoop::EventLoop()
    : looping_(false)
    , quit_(false)
    , callingPendingFunctors_(false)
    , threadId_(CurrentThread::tid())
    , poller_(Poller::newDefaultPoller(this))
    , wakeupFd_(createEventfd())
    , wakeupChannel_(new Channel(this, wakeupFd_))
{
    LOG_DEBUG("EventLoop created %p in thread %d\n", this, threadId_);
    if (t_loopInThisThread) {
        LOG_FATAL("Another Event:oop %p exists in this thread %d\n", t_loopInThisThread, threadId_);
    } else {
        t_loopInThisThread = this;
    }
    // 目前这里有wakeupChannel Channel*
    // 需要给他添加相应事件
    // (this->*&EventLoop::handleRead)()
    // lambda 等价写法
    // [this]() { this->handleRead(); }
    // wakeupChannel_->setReadCallback(std::bind(&EventLoop::handleRead, this));
    wakeupChannel_->setReadCallback([this](Timestamp t) {
        this->handleRead();
    });
    wakeupChannel_->enableReading();
}

EventLoop::~EventLoop() {
    wakeupChannel_->disableAll();
    wakeupChannel_->remove();
    close(wakeupFd_);
    t_loopInThisThread = NULL;
}

void EventLoop::loop() {
    looping_ = true;
    quit_ = false;
    LOG_INFO("Eventloop %p start looping \n", this);

    while (!quit_) {
        activeChannels_.clear();
        pollReturnTime_ = poller_->poll(kPollTimeMs, &activeChannels_);
        for (Channel* channel : activeChannels_) {
            channel->handleEvent(pollReturnTime_);
        }
        // 执行当前EventLoop 事件循环需要处理的回调操作
        /**
         * IO 线程  mainloop accept fd <=channel subloop
         * mainloop 事先注册一个回调cb (需要subloop 来执行) wakeup
         */
        doPendingFunctors();
    }
    LOG_INFO("EventLoop %p stop looping. \n", this);
    looping_ = false;
}

void EventLoop::quit() {
    quit_ = true;
    if (!isInLoopThread()) {
        wakeup();
    }
}

void EventLoop::runInLoop(Functor cb) {
    if (isInLoopThread()) {
        cb();
    } else {
        // 在非当前loop线程中执行cb, 就需要唤醒loop所在线程, 执行cb
        queueInLoop(cb);
    }
}
// 把cb 放入队列中, 唤醒loop 所在的线程, 执行cb
void EventLoop::queueInLoop(Functor cb) {
    {
        std::unique_lock<std::mutex> lock(mutex_);
        pendingFunctors_.push_back(std::move(cb));
        // pendingFunctors_.emplace_back(cb);
    }
    // ||callingPendingFunctors_: 当前loop 正在执行回调(doPendingFunctors)
    // 此时需要再次wakeup 写入wakeupFd_ 让epoll 再次启动
    // 防止在执行 doPendingFunctors 期间, pendingFunctors_ 又有任务, 导致时延
    if (!isInLoopThread() ||callingPendingFunctors_) {
        wakeup();
    }
}

void EventLoop::handleRead() {
    uint64_t one = 1;
    ssize_t n = read(wakeupFd_, &one, sizeof(one));
    if (n != sizeof(one)) {
        LOG_ERROR("EventLoop::handleRead() reads %ld bytes instead of 8", n);
    }
}

void EventLoop::wakeup() {
    uint64_t one = 1;
    ssize_t n = write(wakeupFd_, &one, sizeof(one));
    if (n != sizeof(one)) {
        LOG_ERROR("EventLoop::wakeup() writes %lu bytes instead of 8 \n", n);
    }
}

// EventLoop => Poller方法
void EventLoop::updateChannel(Channel* c) {
    poller_->updateChannel(c);
}
void EventLoop::removeChannel(Channel* c) {
    poller_->removeChannel(c);
}
bool EventLoop::hasChannel(Channel* c) {
    return poller_->hasChannel(c);
}

void EventLoop::doPendingFunctors() {
    std::vector<Functor> functors;
    callingPendingFunctors_ = true;

    {
        std::unique_lock<std::mutex> lock(mutex_);
        functors.swap(pendingFunctors_);
    }
    for (const Functor& functor : functors) {
        functor();
    }
    callingPendingFunctors_ = false;

}