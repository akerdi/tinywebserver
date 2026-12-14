#include "EventLoop.h"
#include "Acceptor.h"
#include "InetAddress.h"
#include "noncopyable.h"
#include  "EventLoopThreadPool.h"
#include "Callbacks.h"
#include "TcpConnection.h"
#include "Buffer.h"

#include <functional>
#include <string>
#include <memory>
#include <unordered_map>
#include <atomic>

class TcpServer : noncopyable
{
public:
    using ThreadInitCallback = std::function<void(EventLoop*)>;

    enum Option {
        kNoReusePort,
        kReusePort,

    };
    TcpServer(EventLoop* loop,
        const InetAddress& listenAddr,
        const std::string& nameArg,
        Option option = kNoReusePort
    );
    ~TcpServer();

    void setThreadInitCallback(const ThreadInitCallback& cb) { threadInitCallback_ = std::move(cb); }
    void setConnectionCallback(const ConnectionCallback& cb) { connectionCallback_ = std::move(cb); }
    void setMessageCallback(const MessageCallback& cb) { messageCallback_ = std::move(cb); }
    void setWriteCompleteCallback(const WriteCompleteCallback& cb) { writeCompleteCallback_ = std::move(cb); }
    // 设置顶层subloop 的个数
    void setThreadNum(int numThreads);

    // 开启服务器监听
    void start();

private:

    void newConnection(int sockfd, const InetAddress& peerAddr);
    void removeConnection(const TcpConnectionPtr& conn);
    void removeConnectionInLoop(const TcpConnectionPtr& conn);


    using ConnectionMap = std::unordered_map<std::string, TcpConnectionPtr>;

    EventLoop* loop_;
    const std::string ipPort_;
    const std::string name_;
    // 运行在mainloop, 任务就是监听连接事件
    std::unique_ptr<Acceptor> acceptor_;
    // one loop per thread
    std::shared_ptr<EventLoopThreadPool> threadPool_;

    // 有新链接时的回调
    ConnectionCallback connectionCallback_;
    // 有读写消息时的回调
    MessageCallback messageCallback_;
    // 消息发送完成以后的回调
    WriteCompleteCallback writeCompleteCallback_;

    // loop 线程初始化的回调
    ThreadInitCallback threadInitCallback_;

    std::atomic_int started_;

    int nextConnId_;
    // 保存所有的连接
    ConnectionMap connections_;
};


