# mymuduo 项目结构与时序图

> 基于当前工作区代码整理（`EventLoop` / `Channel` / `Poller` / `TcpServer` / `TcpConnection` / `Acceptor` / `EventLoopThreadPool` / `Buffer` 等）。
> 架构模型：**单 Reactor 主从模型（one loop per thread）** —— main loop 只负责 `accept` 新连接，N 个 sub loop（IO 线程）各自持有一个 `EventLoop + EPollPoller`，负责所属连接的读写事件。

---

## 1. 整体分层结构图

```mermaid
flowchart TB
    subgraph APP["应用层"]
        MAIN["main()<br/>example/testserver.cpp"]
        ECHO["EchoServer<br/>onConnection / onMessage"]
    end

    subgraph NET["网络层（面向连接）"]
        TS["TcpServer<br/>连接管理 / 回调分发"]
        ACC["Acceptor<br/>监听 listenfd / accept"]
        TC["TcpConnection<br/>单个 TCP 连接"]
        ETP["EventLoopThreadPool<br/>IO 线程池 / 轮询取 loop"]
        ET["EventLoopThread<br/>封装 EventLoop 线程"]
    end

    subgraph REACTOR["Reactor 核心（事件循环与分发）"]
        EL["EventLoop<br/>事件循环 / pendingFunctors / eventfd 唤醒"]
        CH["Channel<br/>fd + 关心事件 + 回调"]
        PO["Poller（抽象）<br/>IO 复用接口"]
        EP["EPollPoller<br/>epoll_create / ctl / wait"]
        DP["DefaultPoller.cpp<br/>newDefaultPoller 工厂"]
    end

    subgraph BASE["基础组件"]
        SOCK["Socket<br/>bind/listen/accept4/setsockopt"]
        ADDR["InetAddress<br/>sockaddr_in 封装"]
        BUF["Buffer<br/>inputBuffer / outputBuffer"]
        TH["Thread / CurrentThread<br/>线程封装 / tid 缓存"]
        LOG["Logger / Timestamp<br/>日志 / 时间"]
        CB["Callbacks.h<br/>回调类型定义"]
    end

    MAIN --> ECHO
    ECHO --> TS
    TS --> ACC
    TS --> TC
    TS --> ETP
    ETP --> ET
    ET --> EL
    ACC --> SOCK
    ACC --> CH
    TC --> SOCK
    TC --> CH
    TC --> BUF
    ACC --> ADDR
    TC --> ADDR
    TS --> EL
    CH --> EL
    EL --> PO
    PO --> DP
    EP --> PO
    EL --> TH
    TS --> CB
    TC --> CB
    TS --> LOG
    TC --> LOG
```

ASCII 版（自底向上看调用支撑关系）：

```
┌───────────────────────────────────────────────────────────────┐
│  应用层:      main() ── EchoServer(onConnection/onMessage)     │
├───────────────────────────────────────────────────────────────┤
│  网络层:  TcpServer ── Acceptor ── TcpConnection              │
│               │                       │                       │
│               └── EventLoopThreadPool ┴── EventLoopThread     │
├───────────────────────────────────────────────────────────────┤
│  Reactor:     EventLoop ── Channel ── Poller(抽象)            │
│                   │                      └── EPollPoller      │
├───────────────────────────────────────────────────────────────┤
│  基础组件: Socket / InetAddress / Buffer / Thread /            │
│           CurrentThread / Timestamp / Logger / Callbacks       │
└───────────────────────────────────────────────────────────────┘
```

---

## 2. 核心类关系图（持有 / 依赖）

```mermaid
classDiagram
    direction LR

    class EventLoop {
        -unique_ptr~Poller~ poller_
        -int wakeupFd_
        -unique_ptr~Channel~ wakeupChannel_
        -vector~Channel*~ activeChannels_
        -vector~Functor~ pendingFunctors_
        -mutex mutex_
        -pid_t threadId_
        +loop()
        +quit()
        +runInLoop(cb)
        +queueInLoop(cb)
        +wakeup()
        +updateChannel(c)
        +removeChannel(c)
    }

    class Poller {
        <<abstract>>
        -unordered_map~int,Channel*~ channels_
        +poll(timeoutMs, activeChannels)*
        +updateChannel(channel)*
        +removeChannel(channel)*
    }

    class EPollPoller {
        -int epollfd_
        -vector~epoll_event~ events_
        +poll(timeoutMs, activeChannels)
        +updateChannel(channel)
        +removeChannel(channel)
        -fillActiveChannels(numEvents, activeChannels)
        -update(op, channel)
    }

    class Channel {
        -EventLoop* loop_
        -int fd_
        -int events_
        -int revents_
        -int index_
        -weak_ptr~void~ tie_
        -ReadEventCallback readCallback_
        -EventCallback writeCallback_
        -EventCallback closeCallback_
        -EventCallback errorCallback_
        +handleEvent(receiveTime)
        +enableReading() / enableWriting()
        +disableAll()
        +update()
        +remove()
    }

    class Socket {
        -int sockfd_
        +bindAddress() / listen()
        +accept(peeraddr)
        +shutdownWrite()
    }

    class InetAddress {
        -sockaddr_in addr_
    }

    class Buffer {
        -vector~char~ buffer_
        -size_t readerIndex_
        -size_t writerIndex_
        +readFd(fd, errno)
        +writeFd(fd, errno)
        +append() / retrieve()
    }

    class Acceptor {
        -EventLoop* loop_
        -Socket acceptSocket_
        -Channel acceptChannel_
        -NewConnectionCallback newConnectionCallback_
        +listen()
        -handleRead()
    }

    class TcpServer {
        -EventLoop* loop_
        -unique_ptr~Acceptor~ acceptor_
        -shared_ptr~EventLoopThreadPool~ threadPool_
        -ConnectionMap connections_
        -int nextConnId_
        +start()
        +setThreadNum()
        -newConnection(sockfd, peerAddr)
        -removeConnection(conn)
        -removeConnectionInLoop(conn)
    }

    class TcpConnection {
        -EventLoop* loop_
        -string name_
        -atomic_int state_
        -unique_ptr~Socket~ socket_
        -unique_ptr~Channel~ channel_
        -Buffer inputBuffer_
        -Buffer outputBuffer_
        -ConnectionCallback connectionCallback_
        -MessageCallback messageCallback_
        -CloseCallback closeCallback_
        +connectEstablished()
        +connectDestroyed()
        +send(buf)
        +shutdown()
        -handleRead() / handleWrite() / handleClose() / handleError()
    }

    class EventLoopThreadPool {
        -EventLoop* baseLoop_
        -vector~unique_ptr~EventLoopThread~~ threads_
        -vector~EventLoop*~ loops_
        -int next_
        +start(cb)
        +getNextLoop()
    }

    class EventLoopThread {
        -EventLoop* loop_
        -Thread thread_
        -mutex mutex_
        -condition_variable cond_
        +startLoop()
        -threadFunc()
    }

    class Thread {
        -shared_ptr~thread~ thread_
        -pid_t tid_
        -ThreadFunc func_
        +start() / join()
    }

    EventLoop *-- Poller
    EPollPoller --|> Poller
    EventLoop *-- Channel : wakeupChannel_
    EventLoop o-- Channel : activeChannels_
    Channel --> EventLoop : update/remove
    Channel ..> Poller : 通过 EventLoop
    Poller o-- Channel : channels_[fd]

    Acceptor *-- Socket
    Acceptor *-- Channel
    Socket ..> InetAddress

    TcpServer *-- Acceptor
    TcpServer *-- EventLoopThreadPool
    TcpServer o-- TcpConnection : connections_
    TcpConnection *-- Socket
    TcpConnection *-- Channel
    TcpConnection *-- Buffer : in / out
    TcpConnection ..> EventLoop

    EventLoopThreadPool *-- EventLoopThread
    EventLoopThread --> EventLoop
    EventLoopThread *-- Thread
```

**持有关系要点**

| 组合关系 | 说明 |
|---|---|
| `EventLoop` → `Poller` (`unique_ptr`) | 每个 loop 一个 IO 复用器，构造时由 `newDefaultPoller()` 创建 `EPollPoller` |
| `EventLoop` → `wakeupChannel_` | 绑定 `eventfd`，用于跨线程唤醒 `epoll_wait` |
| `Poller` → `channels_` (`unordered_map<fd, Channel*>`) | 记录已注册的 fd 与对应 Channel |
| `Channel` → `EventLoop*` | 事件变更（enable/disable/remove）均回调所属 loop |
| `TcpServer` → `Acceptor` | 只在 main loop 工作，监听 listenfd |
| `TcpServer` → `connections_` (`map<connName, TcpConnectionPtr>`) | 管理所有活跃连接，main loop 线程内访问 |
| `TcpConnection` → `Socket` + `Channel` + `Buffer×2` | 一个连接一个 fd、一个 Channel、读/写缓冲各一 |
| `EventLoopThreadPool` → `EventLoopThread` → `EventLoop` | N 个 sub loop，轮询分配给新连接 |

---

## 3. 文件清单与职责

| 文件 | 职责 | 关键接口 |
|---|---|---|
| [EventLoop.h](EventLoop.h) / [EventLoop.cpp](EventLoop.cpp) | 事件循环核心：poll 事件、分发 Channel、执行跨线程任务、eventfd 唤醒 | `loop()` `runInLoop()` `queueInLoop()` `wakeup()` `doPendingFunctors()` |
| [Channel.h](Channel.h) / [Channel.cpp](Channel.cpp) | 封装 fd + 关注事件 `events_` + 实际事件 `revents_` + 四类回调 | `enableReading()` `handleEvent()` `update()` `remove()` `tie()` |
| [Poller.h](Poller.h) / [Poller.cpp](Poller.cpp) | IO 复用抽象基类，维护 fd→Channel 映射 | `poll()` `updateChannel()` `removeChannel()` `newDefaultPoller()` |
| [EPollPoller.h](EPollPoller.h) / [EPollPoller.cpp](EPollPoller.cpp) | epoll 实现：`epoll_create1` / `epoll_ctl` / `epoll_wait` | `fillActiveChannels()` `update(op, channel)` |
| [DefaultPoller.cpp](DefaultPoller.cpp) | 工厂函数，默认返回 `EPollPoller` | `Poller::newDefaultPoller()` |
| [TcpServer.h](TcpServer.h) / [TcpServer.cpp](TcpServer.cpp) | TCP 服务器：持有 Acceptor、线程池、连接表，处理新连接/移除连接 | `start()` `setThreadNum()` `newConnection()` `removeConnection()` |
| [TcpConnection.h](TcpConnection.h) / [TcpConnection.cpp](TcpConnection.cpp) | 单连接生命周期与读写：状态机、输入/输出缓冲、发送、关闭 | `connectEstablished()` `handleRead()` `handleWrite()` `send()` `shutdown()` |
| [Acceptor.h](Acceptor.h) / [Acceptor.cpp](Acceptor.cpp) | 监听 socket 封装：bind/listen/accept，监听 Channel 可读回调 | `listen()` `handleRead()` |
| [EventLoopThreadPool.h](EventLoopThreadPool.h) / [EventLoopThreadPool.cpp](EventLoopThreadPool.cpp) | 管理 N 个 IO 线程，轮询返回下一个 loop | `start()` `getNextLoop()` |
| [EventLoopThread.h](EventLoopThread.h) / [EventLoopThread.cpp](EventLoopThread.cpp) | 在子线程中创建并运行 EventLoop，同步返回 loop 指针 | `startLoop()` `threadFunc()` |
| [Socket.h](Socket.h) / [Socket.cpp](Socket.cpp) | 系统 socket 调用封装（非阻塞、CLOEXEC） | `bindAddress()` `listen()` `accept()` `shutdownWrite()` `setReusePort()` |
| [InetAddress.h](InetAddress.h) / [InetAddress.cpp](InetAddress.cpp) | 地址/端口封装与 `toIpPort()` | `toIp()` `toPort()` |
| [Buffer.h](Buffer.h) / [Buffer.cpp](Buffer.cpp) | 应用层缓冲区（readerIndex/writerIndex + 8 字节 prepend） | `readFd()` `writeFd()` `append()` `retrieveAllAsString()` |
| [Thread.h](Thread.h) / [Thread.cpp](Thread.cpp) | `std::thread` 封装，用信号量等待 tid 就绪 | `start()` `join()` |
| [CurrentThread.h](CurrentThread.h) / [CurrentThread.cpp](CurrentThread.cpp) | thread_local 缓存线程 tid | `tid()` `cacheTid()` |
| [Callbacks.h](Callbacks.h) | 回调类型定义：Connection/Message/WriteComplete/Close/HighWaterMark | `TcpConnectionPtr` |
| [Timestamp.h](Timestamp.h) / [Timestamp.cpp](Timestamp.cpp) | 微秒时间戳 | `now()` `toString()` |
| [Logger.h](Logger.h) / [Logger.cpp](Logger.cpp) | 单例日志 + 宏 `LOG_INFO/ERROR/FATAL/DEBUG` | `Logger::instance()` |
| [noncopyable.h](noncopyable.h) | 禁止拷贝基类 | — |
| [example/testserver.cpp](example/testserver.cpp) | EchoServer 示例：回显消息并关闭连接，3 个 IO 线程 | `main()` `onConnection()` `onMessage()` |

---

## 4. 线程模型图

```mermaid
flowchart LR
    subgraph MAIN["main 线程"]
        ML["EventLoop (main loop)<br/>EPollPoller #0"]
        ACC["Acceptor<br/>listenfd 注册在 main loop"]
        CONNMAP["connections_ 表"]
    end

    subgraph SUB1["IO 线程 1"]
        L1["EventLoop #1<br/>EPollPoller #1 + eventfd"]
        C1["TcpConnection A<br/>Channel(connfd)"]
    end

    subgraph SUB2["IO 线程 2"]
        L2["EventLoop #2<br/>EPollPoller #2 + eventfd"]
        C2["TcpConnection B<br/>Channel(connfd)"]
    end

    subgraph SUB3["IO 线程 3"]
        L3["EventLoop #3<br/>EPollPoller #3 + eventfd"]
        C3["TcpConnection C<br/>Channel(connfd)"]
    end

    KERNEL["内核 epoll 实例<br/>每个 Poller 一个 epollfd"]

    ACC -- "newConnection 轮询 getNextLoop" --> L1
    ACC -- "newConnection 轮询 getNextLoop" --> L2
    ACC -- "newConnection 轮询 getNextLoop" --> L3
    ML --> ACC
    ML --> CONNMAP
    L1 --> C1
    L2 --> C2
    L3 --> C3
    ML --> KERNEL
    L1 --> KERNEL
    L2 --> KERNEL
    L3 --> KERNEL
```

```
            main 线程                          IO 线程 1..N
        ┌──────────────────┐          ┌──────────────────────────┐
        │ EventLoop(main)  │          │ EventLoop(sub) × N       │
        │  └ Acceptor      │  轮询    │  ├ EPollPoller + eventfd │
        │  └ connections_  │ ──────▶  │  └ TcpConnection × M     │
        └──────────────────┘ newConn  └──────────────────────────┘
                 │                                   ▲
                 │ accept(listenfd)                  │ runInLoop / queueInLoop
                 └──────────► 分配 ioLoop ──────────┘ （eventfd 唤醒）
```

- **线程安全约定**：`TcpConnection` 的 Channel、Buffer 只能在其所属 `ioLoop` 线程被操作；跨线程动作统一通过 `ioLoop->runInLoop()` / `queueInLoop()` 投递。
- **main 线程与 IO 线程通信**：`ioLoop->runInLoop(connectEstablished)`、`loop_->runInLoop(removeConnectionInLoop)` 均通过 `pendingFunctors_ + eventfd` 完成。

---

## 5. 启动时序图

```mermaid
sequenceDiagram
    autonumber
    participant M as main()
    participant L as main EventLoop
    participant ES as EchoServer
    participant TS as TcpServer
    participant ACC as Acceptor
    participant POOL as EventLoopThreadPool
    participant ET as EventLoopThread
    participant T as Thread
    participant SUB as sub EventLoop
    participant EP as EPollPoller

    M->>L: 构造 main EventLoop
    L->>EP: Poller::newDefaultPoller(this)
    L->>L: createEventfd()
    L->>L: wakeupChannel_->enableReading()
    L->>EP: updateChannel(wakeupChannel) → EPOLL_CTL_ADD

    M->>ES: EchoServer(&loop, addr, "EchoServer-01")
    ES->>TS: 构造 TcpServer(loop, addr, name)
    TS->>ACC: new Acceptor(loop, addr, reusePort)
    ACC->>ACC: socket/bind/setReuseAddr/setReusePort
    ACC->>ACC: acceptChannel_.setReadCallback(handleRead)
    TS->>ACC: setNewConnectionCallback(newConnection)
    TS->>POOL: new EventLoopThreadPool(loop, name)
    ES->>TS: setConnectionCallback / setMessageCallback
    ES->>TS: setThreadNum(3)

    M->>ES: server.start()
    ES->>TS: start()
    TS->>POOL: start(threadInitCallback)
    loop i = 0,1,2
        POOL->>ET: new EventLoopThread(cb, name+i)
        POOL->>ET: startLoop()
        ET->>T: thread_.start()
        Note over T: 新线程执行 threadFunc
        T->>SUB: 构造 EventLoop（独立 EPollPoller + eventfd）
        SUB->>EP: wakeupChannel enableReading
        ET->>ET: lock: loop_ = &loop, notify_one
        ET-->>POOL: 返回 loop 指针，加入 loops_
    end
    POOL-->>TS: 启动完成
    TS->>L: runInLoop(Acceptor::listen)（已在主线程，直接执行）
    L->>ACC: listen()
    ACC->>ACC: socket listen() + acceptChannel enableReading()
    ACC->>EP: updateChannel(acceptChannel) → EPOLL_CTL_ADD listenfd

    M->>L: loop.loop()
    L->>EP: poll(kPollTimeMs=10000, activeChannels)
    Note over L,EP: epoll_wait 阻塞等待事件
```

ASCII 流程：

```
main()
 ├─ 构造 EventLoop loop
 │    ├─ poller_ = new EPollPoller(this)       // epoll_create1
 │    └─ wakeupFd_ = eventfd(); wakeupChannel_->enableReading()
 ├─ EchoServer server(&loop, InetAddress(18000), "EchoServer-01")
 │    ├─ TcpServer 构造：Acceptor(listen socket bind) + EventLoopThreadPool
 │    ├─ setConnectionCallback / setMessageCallback
 │    └─ setThreadNum(3)
 ├─ server.start()
 │    ├─ threadPool_->start()  → 创建 3 个 EventLoopThread，各自 startLoop() 返回 EventLoop*
 │    └─ loop_->runInLoop(Acceptor::listen) → listen + listenfd 加入 main epoll
 └─ loop.loop()  // 进入 epoll_wait
```

---

## 6. 新连接建立时序图

```mermaid
sequenceDiagram
    autonumber
    participant K as 内核 epoll (main)
    participant ML as main EventLoop
    participant CH as acceptChannel
    participant ACC as Acceptor
    participant TS as TcpServer
    participant POOL as EventLoopThreadPool
    participant TC as TcpConnection
    participant IL as sub EventLoop (ioLoop)
    participant EP as EPollPoller(sub)

    K-->>ML: epoll_wait 返回 listenfd EPOLLIN
    ML->>ML: EPollPoller::poll → fillActiveChannels（set_revents, 加入 activeChannels）
    ML->>CH: channel->handleEvent(pollReturnTime_)
    CH->>CH: handleEventWithGuard → readCallback_(time)
    CH->>ACC: handleRead()
    ACC->>ACC: acceptSocket_.accept(&peerAddr)  // accept4 非阻塞+CLOEXEC
    ACC->>TS: newConnectionCallback_(connfd, peerAddr)
    TS->>POOL: getNextLoop()  // 轮询选择 sub loop
    POOL-->>TS: ioLoop
    TS->>TS: connName = name_ipPort#id; getsockname(localAddr)
    TS->>TC: new TcpConnection(ioLoop, connName, connfd, localAddr, peerAddr)
    Note over TC: socket_ = Socket(connfd)；channel_ = Channel(ioLoop, connfd)<br/>设置 read/write/close/error 回调；setKeepAlive(true)
    TS->>TS: connections_[connName] = conn
    TS->>TC: 拷贝 connection / message / writeComplete 回调
    TS->>TC: setCloseCallback(bind TcpServer::removeConnection)
    TS->>IL: ioLoop->runInLoop(bind TcpConnection::connectEstablished, conn)
    Note over TS,IL: 跨线程：queueInLoop 加锁 push pendingFunctors_，wakeup() 写 eventfd
    IL->>IL: epoll_wait 被 wakeupFd_ 唤醒
    IL->>IL: wakeupChannel handleEvent → EventLoop::handleRead（读 eventfd）
    IL->>IL: doPendingFunctors() 取出并执行 connectEstablished
    IL->>TC: connectEstablished()
    TC->>TC: setState(kConnected); channel_->tie(shared_from_this())
    TC->>EP: channel_->enableReading() → updateChannel → EPOLL_CTL_ADD connfd
    TC->>TC: connectionCallback_(shared_from_this())
    Note over TC: EchoServer::onConnection 打印 Connection UP
```

ASCII 调用链：

```
main loop epoll_wait
  └─ listenfd 可读
      └─ acceptChannel.handleEvent()
          └─ Acceptor::handleRead()
              └─ Socket::accept()  → connfd
                  └─ TcpServer::newConnection(connfd, peerAddr)
                      ├─ threadPool_->getNextLoop() → ioLoop
                      ├─ new TcpConnection(ioLoop, ...)
                      ├─ connections_[connName] = conn
                      └─ ioLoop->runInLoop(connectEstablished)   ← 跨线程投递
                            └─ [IO 线程] queueInLoop → wakeup(eventfd)
                                  └─ epoll_wait 返回 → handleRead 读 eventfd
                                      └─ doPendingFunctors()
                                          └─ TcpConnection::connectEstablished()
                                              ├─ state = kConnected
                                              ├─ channel.tie(shared_from_this())
                                              ├─ channel.enableReading() → EPOLL_CTL_ADD connfd
                                              └─ connectionCallback_(conn)  // onConnection UP
```

---

## 7. 读消息 / 回显发送时序图（EchoServer 示例）

```mermaid
sequenceDiagram
    autonumber
    participant K as epoll (IO 线程)
    participant EL as EventLoop
    participant CH as conn Channel
    participant TC as TcpConnection
    participant BUF as inputBuffer
    participant APP as EchoServer::onMessage
    participant OUT as outputBuffer

    K-->>EL: epoll_wait 返回 connfd EPOLLIN
    EL->>EL: poll() → fillActiveChannels
    EL->>CH: handleEvent(pollReturnTime_)
    CH->>CH: tie 守卫 lock 成功 → handleEventWithGuard
    CH->>TC: readCallback_(receiveTime) → handleRead()
    TC->>BUF: readFd(fd, &saveErrno)  // readv 双 iovec：Buffer 可写区 + 64KB extrabuf
    BUF-->>TC: n > 0
    TC->>APP: messageCallback_(conn, &inputBuffer_, receiveTime)
    APP->>BUF: retrieveAllAsString()
    APP->>TC: conn->send(msg)
    Note over TC: 看 state_ == kConnected 且在 loop 线程<br/>直接 sendInLoop → ::write(fd, msg, len)
    TC->>TC: sendInLoop(message, len)
    alt 一次性写完 remaining == 0
        TC->>TC: queueInLoop(writeCompleteCallback_)
    else 未写完 remaining > 0（或 EWOULDBLOCK）
        TC->>OUT: append(剩余数据)
        TC->>CH: enableWriting() → EPOLL_CTL_MOD 加 EPOLLOUT
        Note over K,TC: 后续 epoll 返回 EPOLLOUT → handleWrite()
        K-->>EL: connfd EPOLLOUT
        EL->>CH: handleEvent → writeCallback_ → handleWrite()
        TC->>OUT: writeFd(fd, &errno) → retrieve(n)
        TC->>CH: readableBytes == 0 → disableWriting()
        TC->>TC: queueInLoop(writeCompleteCallback_)
        opt state == kDisconnecting
            TC->>TC: shutdownInLoop() → shutdown(SHUT_WR)
        end
    end
    APP->>TC: conn->shutdown()
    TC->>TC: state = kDisconnecting; runInLoop(shutdownInLoop)
    TC->>TC: 若 !channel.isWriting() → socket_->shutdownWrite()
```

ASCII 读链路：

```
epoll_wait(POLLIN)
  └─ EventLoop::loop()
      ├─ poller_->poll() → activeChannels 填充（set_revents）
      └─ channel->handleEvent(now)
          └─ handleEventWithGuard()
              └─ readCallback_(now)
                  └─ TcpConnection::handleRead(now)
                      ├─ inputBuffer_.readFd(fd)          // readv
                      ├─ n > 0  → messageCallback_(conn, &inputBuffer_, now)
                      ├─ n == 0 → handleClose()
                      └─ n < 0  → handleError()
```

写链路（含"写不完"分支）：

```
TcpConnection::send(msg)
  ├─ 在 loop 线程 → sendInLoop()
  └─ 非 loop 线程 → loop_->runInLoop(sendInLoop)
        ├─ !isWriting && outputBuffer 为空 → ::write(fd)
        │     ├─ remaining == 0 → queueInLoop(writeCompleteCallback_)
        │     └─ remaining > 0  → outputBuffer_.append() + enableWriting()
        │                          └─ epoll EPOLLOUT → handleWrite()
        │                                └─ writeFd + retrieve
        │                                    └─ 缓冲清空 → disableWriting + writeComplete
        └─ 达到高水位（默认 64MB）→ queueInLoop(highWaterMarkCallback_)
```

---

## 8. 连接关闭时序图

```mermaid
sequenceDiagram
    autonumber
    participant K as epoll (IO 线程)
    participant EL as EventLoop(ioLoop)
    participant CH as conn Channel
    participant TC as TcpConnection
    participant APP as 业务回调
    participant ML as main EventLoop
    participant TS as TcpServer

    alt 对端关闭（读返回 0）
        K-->>EL: EPOLLIN
        EL->>CH: handleEvent
        CH->>TC: handleRead()
        TC->>TC: inputBuffer_.readFd() 返回 0
        TC->>TC: handleClose()
    else 对端半关闭 / HUP
        K-->>EL: EPOLLHUP（无 EPOLLIN）
        EL->>CH: handleEvent
        CH->>TC: closeCallback_() → handleClose()
    else 对端 RST / 错误
        K-->>EL: EPOLLERR
        EL->>CH: handleEvent
        CH->>TC: errorCallback_() → handleError()（getsockopt SO_ERROR 仅日志）
    end

    TC->>TC: setState(kDisconnected); channel_->disableAll()
    TC->>APP: connectionCallback_(conn)  // EchoServer::onConnection Down
    TC->>TS: closeCallback_(conn) → TcpServer::removeConnection(conn)
    Note over TS: 当前在 IO 线程，需要切回 main loop 操作 connections_
    TS->>ML: loop_->runInLoop(removeConnectionInLoop, conn)
    ML->>TS: removeConnectionInLoop(conn)
    TS->>TS: connections_.erase(conn->name())
    TS->>EL: ioLoop->queueInLoop(TcpConnection::connectDestroyed, conn)
    EL->>TC: connectDestroyed()
    TC->>TC: channel_->disableAll() / channel_->remove()（EPOLL_CTL_DEL + erase）
    Note over TC: 所有 shared_ptr 引用释放后 ~TcpConnection → ~Socket → close(fd)
```

主动关闭（`conn->shutdown()`）：

```
shutdown(): state kConnected → kDisconnecting → runInLoop(shutdownInLoop)
  ├─ channel 未在写（outputBuffer 空）→ socket_->shutdownWrite()  (SHUT_WR)
  └─ channel 正在写 → 等 handleWrite 把 outputBuffer 发完后再 shutdownInLoop
```

---

## 9. 跨线程任务投递 / 唤醒时序图

```mermaid
sequenceDiagram
    autonumber
    participant CALLER as 调用方线程（如 main loop）
    participant EL as 目标 EventLoop（IO 线程）
    participant Q as pendingFunctors_ + mutex_
    participant FD as wakeupFd_（eventfd）
    participant EP as 目标 EPollPoller

    CALLER->>EL: runInLoop(cb)
    alt 已在 loop 所属线程
        EL->>CALLER: 直接 cb()
    else 跨线程
        CALLER->>EL: queueInLoop(cb)
        EL->>Q: unique_lock；pendingFunctors_.push_back(cb)
        alt !isInLoopThread() 或 callingPendingFunctors_
            EL->>FD: wakeup()：write(eventfd, uint64 1, 8)
        end
        FD-->>EP: epoll_wait 返回 wakeupFd_ EPOLLIN
        EP->>EL: activeChannels 包含 wakeupChannel_
        EL->>EL: wakeupChannel_->handleEvent → handleRead() 读走 eventfd 计数器
        EL->>EL: doPendingFunctors()
        EL->>Q: lock + swap(functors, pendingFunctors_)（缩短临界区）
        loop 遍历 functors
            EL->>EL: functor() 执行回调（锁外执行）
        end
    end
```

ASCII 图：

```
调用方线程                                 目标 loop 线程
    │ runInLoop(cb) / queueInLoop(cb)
    ├─ 加锁 push pendingFunctors_ ──────────┐
    ├─ wakeup(): write(eventfd, 1)          │
    │                                       ▼
    │                         epoll_wait 返回 → wakeupChannel::handleRead()
    │                         EventLoop::handleRead() 清空 eventfd
    │                         EventLoop::doPendingFunctors()
    │                           ├─ lock + swap 出任务列表
    │                           └─ 逐个执行 functor()
    └─ quit(): quit_=true，非 loop 线程时同样 wakeup() 让 epoll_wait 立即退出
```

关键点：
- `wakeupFd_` 是 `eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC)`，每个 `EventLoop` 一个。
- `queueInLoop` 中 `callingPendingFunctors_` 为真时也要 `wakeup()`，防止"正在执行回调期间又来了新任务"导致下一轮 `epoll_wait` 迟迟不返回。
- `doPendingFunctors` 先用 `swap` 把任务挪到局部变量，再在锁外执行，避免锁内执行耗时回调。

---

## 10. 事件分发总链路（Channel / Poller / EventLoop）

```mermaid
flowchart TB
    A["epoll_wait 返回就绪事件"] --> B["EPollPoller::poll()"]
    B --> C["fillActiveChannels()<br/>set_revents + push Channel*"]
    C --> D["EventLoop::loop()<br/>遍历 activeChannels_"]
    D --> E["Channel::handleEvent(t)"]
    E --> F{"tied_ ?"}
    F -- "weak_ptr lock 成功 / 未 tie" --> G["handleEventWithGuard(t)"]
    F -- "对象已销毁" --> X["跳过"]
    G --> H{"revents_ 判断"}
    H -- "EPOLLHUP 且无 EPOLLIN" --> C1["closeCallback_()"]
    H -- "EPOLLERR" --> C2["errorCallback_()"]
    H -- "EPOLLIN | EPOLLPRI" --> C3["readCallback_(t)"]
    H -- "EPOLLOUT" --> C4["writeCallback_()"]
    C1 --> TC["TcpConnection::handleClose()"]
    C2 --> TE["TcpConnection::handleError()"]
    C3 --> TR["TcpConnection::handleRead()"]
    C4 --> TW["TcpConnection::handleWrite()"]
```

**Channel 事件注册链路**：

```
Channel::enableReading() / enableWriting() / disableAll()
  └─ events_ 位运算修改
      └─ Channel::update()
          └─ EventLoop::updateChannel(this)
              └─ Poller::updateChannel(this)     [虚函数 → EPollPoller]
                  └─ EPollPoller::updateChannel(channel)
                      ├─ index == kNew(-1)    → channels_[fd]=ch; index=kAdded; epoll_ctl(ADD)
                      ├─ index == kDeleted(2) → index=kAdded; epoll_ctl(ADD)
                      ├─ index == kAdded(1) 且 isNoneEvent() → epoll_ctl(DEL); index=kDeleted
                      └─ index == kAdded(1) 否则 → epoll_ctl(MOD)

Channel::remove()
  └─ EventLoop::removeChannel()
      └─ EPollPoller::removeChannel()
          ├─ channels_.erase(fd)
          ├─ index == kAdded → epoll_ctl(DEL)
          └─ index = kNew
```

**Poller 中 fd 与 Channel 的关联方式**：
- `EPollPoller::update()` 把 `event.data.ptr = channel`；`epoll_wait` 返回后 `fillActiveChannels` 直接 `static_cast<Channel*>(events_[i].data.ptr)`，无需查表。
- `Poller::channels_` 用于 `hasChannel()` / 日志统计 fd 总数。

---

## 11. 状态机

### 11.1 TcpConnection 状态

```mermaid
stateDiagram-v2
    [*] --> kConnecting: new TcpConnection
    kConnecting --> kConnected: connectEstablished()
    kConnected --> kDisconnecting: shutdown()
    kConnected --> kDisconnected: handleClose()
    kDisconnecting --> kDisconnected: handleClose()
    kDisconnected --> [*]: connectDestroyed() / 引用计数归零析构
    note right of kConnecting
        仅构造完成，尚未 enableReading
    end note
    note right of kDisconnecting
        已调用 shutdown，
        等写缓冲排空后 SHUT_WR
    end note
```

`send()` 只在 `state_ == kConnected` 时生效；`connectDestroyed()` 只在 `kConnected` 状态才回调一次 `connectionCallback_`（此时打印 Down）。

### 11.2 Channel 在 Poller 中的 index_ 状态

```mermaid
stateDiagram-v2
    [*] --> kNew: Channel 构造 index_ = -1
    kNew --> kAdded: updateChannel() 首次 ADD
    kAdded --> kDeleted: events_ 为空（disableAll）→ DEL
    kDeleted --> kAdded: 重新 enable → ADD
    kAdded --> kNew: removeChannel() → DEL + erase
    kDeleted --> kNew: removeChannel()
```

### 11.3 Buffer 指针布局

```
 buffer_.size() = kCheapPrepend(8) + initialSize(1024)
 ┌────────────┬────────────────────┬──────────────────────┐
 │ prepend 区 │   readableBytes    │    writableBytes     │
 │  (8 字节)  │  readerIndex_→writer│ writerIndex_→末尾     │
 └────────────┴────────────────────┴──────────────────────┘
               ↑ readerIndex_        ↑ writerIndex_
 peek() = begin + readerIndex_
 beginWrite() = begin + writerIndex_
 retrieve(len)  → readerIndex_ += len
 append(data,len) → 写入 beginWrite() 处（应推进 writerIndex_）
 readFd(): 用两个 iovec 读入：Buffer 可写区 + 栈上 64KB extrabuf，超出部分再 append
```

---

## 12. 功能跳转速查（函数调用链）

### ① 初始化与启动

```
main
├─ EventLoop::EventLoop()                                EventLoop.cpp:26
│   ├─ Poller::newDefaultPoller(this)                    DefaultPoller.cpp:6
│   │   └─ new EPollPoller(this)                         EPollPoller.cpp:15
│   ├─ createEventfd()                                   EventLoop.cpp:17
│   ├─ new Channel(this, wakeupFd_)                      Channel.cpp:12
│   ├─ setReadCallback(handleRead)                       EventLoop.cpp:47
│   └─ wakeupChannel_->enableReading()                   Channel.h:67
│       └─ Channel::update → EventLoop::updateChannel    Channel.cpp:32 / EventLoop.cpp:129
│           └─ EPollPoller::updateChannel → epoll_ctl(ADD)
├─ TcpServer::TcpServer()                                TcpServer.cpp:17
│   ├─ new Acceptor(loop, listenAddr, ...)               Acceptor.cpp:18
│   │   ├─ createNonblocking()                           Acceptor.cpp:10
│   │   ├─ acceptSocket_.setReuseAddr/Port/bindAddress   Socket.cpp:14
│   │   └─ acceptChannel_.setReadCallback(handleRead)    Acceptor.cpp:28
│   ├─ new EventLoopThreadPool(loop, name_)              EventLoopThreadPool.cpp:6
│   └─ acceptor_->setNewConnectionCallback(newConnection) TcpServer.cpp:33
├─ EchoServer 设置回调 / setThreadNum(3)                  testserver.cpp:17-23
└─ TcpServer::start()                                    TcpServer.cpp:57
    ├─ threadPool_->start(cb)                            EventLoopThreadPool.cpp:20
    │   └─ for each thread:
    │       ├─ new EventLoopThread(cb, name)             EventLoopThread.cpp:8
    │       └─ EventLoopThread::startLoop()              EventLoopThread.cpp:32
    │           ├─ Thread::start()                       Thread.cpp:27
    │           │   └─ 新线程 threadFunc()               EventLoopThread.cpp:48
    │           │       ├─ EventLoop loop（子线程内构造）
    │           │       ├─ callback_(&loop)
    │           │       └─ cond_.notify_one()
    │           └─ cond_.wait(loop_ != nullptr) → 返回 loop*
    └─ loop_->runInLoop(Acceptor::listen)                EventLoop.cpp:89
        └─ [主线程直接执行] Acceptor::listen()           Acceptor.cpp:35
            ├─ acceptSocket_.listen()                    Socket.cpp:20
            └─ acceptChannel_.enableReading() → EPOLL_CTL_ADD listenfd
```

### ② 新连接接入

```
main EventLoop::loop() → EPollPoller::poll()             EventLoop.cpp:60 / EPollPoller.cpp:29
└─ Channel::handleEvent → handleEventWithGuard           Channel.cpp:41/53
    └─ readCallback_ → Acceptor::handleRead()            Acceptor.cpp:41
        └─ Socket::accept(&peerAddr)                     Socket.cpp:25  (accept4)
            └─ newConnectionCallback_ → TcpServer::newConnection()   TcpServer.cpp:64
                ├─ threadPool_->getNextLoop()            EventLoopThreadPool.cpp:35
                ├─ getsockname() / InetAddress localAddr
                ├─ new TcpConnection(ioLoop, connName, sockfd, local, peer)  TcpConnection.cpp:18
                │   ├─ socket_(new Socket(sockfd)) + setKeepAlive(true)
                │   ├─ channel_(new Channel(loop, sockfd))
                │   └─ 绑定 handleRead / handleWrite / handleClose / handleError
                ├─ connections_[connName] = conn
                ├─ conn->setConnection/Message/WriteCompleteCallback
                ├─ conn->setCloseCallback(removeConnection)  TcpServer.cpp:94
                └─ ioLoop->runInLoop(connectEstablished)      TcpServer.cpp:97
                    └─ [跨线程] queueInLoop → wakeup() → [IO 线程] doPendingFunctors
                        └─ TcpConnection::connectEstablished() TcpConnection.cpp:59
                            ├─ setState(kConnected)
                            ├─ channel_->tie(shared_from_this())
                            ├─ channel_->enableReading() → EPOLL_CTL_ADD connfd
                            └─ connectionCallback_(conn)
```

### ③ 事件循环与分发

```
EventLoop::loop()                                        EventLoop.cpp:60
├─ activeChannels_.clear()
├─ poller_->poll(kPollTimeMs, &activeChannels_)          EPollPoller.cpp:29
│   ├─ epoll_wait(epollfd_, events_.data, size, timeout)
│   ├─ fillActiveChannels()                              EPollPoller.cpp:51
│   │   ├─ channel->set_revents(events_[i].events)
│   │   └─ activeChannels->push_back(channel)
│   └─ events_.resize(size * 2)  // 满了翻倍
├─ for channel in activeChannels_: channel->handleEvent()
│   └─ handleEventWithGuard → 触发对应 callback
└─ doPendingFunctors()                                   EventLoop.cpp:139
```

### ④ 读事件

```
Channel::handleEventWithGuard()  → readCallback_(t)
└─ TcpConnection::handleRead(t)                          TcpConnection.cpp:75
    ├─ inputBuffer_.readFd(fd, &errno)                   Buffer.cpp:11  (readv)
    ├─ n > 0  → messageCallback_(shared_from_this(), &inputBuffer_, t)
    ├─ n == 0 → handleClose()                            TcpConnection.cpp:112
    └─ n < 0  → handleError()                            TcpConnection.cpp:122
```

### ⑤ 写事件 / 发送

```
TcpConnection::send(const std::string&)                  TcpConnection.cpp:135
├─ state_ == kConnected 才处理
├─ 在 loop 线程 → sendInLoop(msg, len)                   TcpConnection.cpp:152
└─ 非 loop 线程 → loop_->runInLoop(bind sendInLoop,...)
    ├─ kDisconnected → 直接返回
    ├─ !isWriting && outputBuffer 为空 → ::write(fd, msg, len)
    │   ├─ remaining == 0 && writeCompleteCallback_ → queueInLoop(writeCompleteCallback_)
    │   └─ errno EPIPE / ECONNRESET → faultError = true
    └─ remaining > 0（或 EWOULDBLOCK）
        ├─ oldLen + remaining >= highWaterMark_ → queueInLoop(highWaterMarkCallback_)
        ├─ outputBuffer_.append(msg + nwrote, remaining)
        └─ !isWriting → channel_->enableWriting() → EPOLL_CTL_MOD 加 EPOLLOUT

EPOLLOUT 到达
└─ Channel::handleEventWithGuard → writeCallback_()
    └─ TcpConnection::handleWrite()                      TcpConnection.cpp:89
        ├─ outputBuffer_.writeFd(fd, &errno)             Buffer.cpp:36
        ├─ retrieve(n)
        ├─ readableBytes() == 0 → disableWriting() + queueInLoop(writeCompleteCallback_)
        └─ state_ == kDisconnecting → shutdownInLoop()
```

### ⑥ 关闭连接

```
主动: TcpConnection::shutdown()                          TcpConnection.cpp:200
  └─ state kConnected → kDisconnecting
      └─ loop_->runInLoop(shutdownInLoop)                TcpConnection.cpp:208
          └─ !channel_->isWriting() → socket_->shutdownWrite()  (SHUT_WR)

被动/异常:
  ├─ handleRead() n == 0         → handleClose()
  ├─ Channel EPOLLHUP && !EPOLLIN → closeCallback_() → handleClose()
  └─ Channel EPOLLERR            → errorCallback_() → handleError()

TcpConnection::handleClose()                             TcpConnection.cpp:112
├─ setState(kDisconnected)
├─ channel_->disableAll() → EPOLL_CTL_DEL
├─ connectionCallback_(conn)        // 业务感知 Down
└─ closeCallback_(conn)             // TcpServer::removeConnection
    └─ loop_->runInLoop(removeConnectionInLoop)          TcpServer.cpp:100
        └─ [main loop] removeConnectionInLoop()          TcpServer.cpp:106
            ├─ connections_.erase(conn->name())
            └─ ioLoop->queueInLoop(TcpConnection::connectDestroyed)
                └─ [IO 线程] connectDestroyed()           TcpConnection.cpp:66
                    ├─ 若 state == kConnected → disableAll + connectionCallback_
                    └─ channel_->remove() → EPOLL_CTL_DEL + erase
```

### ⑦ 跨线程调度

```
EventLoop::runInLoop(cb)                                 EventLoop.cpp:89
├─ isInLoopThread() → cb()
└─ 否则 → queueInLoop(cb)                                EventLoop.cpp:98
    ├─ lock mutex_; pendingFunctors_.push_back(cb)
    └─ !isInLoopThread() || callingPendingFunctors_ → wakeup()
        └─ write(wakeupFd_, uint64(1), 8)                 EventLoop.cpp:120
            └─ [目标 loop 线程] epoll_wait 返回
                └─ wakeupChannel 可读 → EventLoop::handleRead()   EventLoop.cpp:112
                    └─ read(wakeupFd_, &one, 8)
                └─ doPendingFunctors()                    EventLoop.cpp:139
                    ├─ callingPendingFunctors_ = true
                    ├─ lock + functors.swap(pendingFunctors_)
                    ├─ 锁外逐个 functor()
                    └─ callingPendingFunctors_ = false

EventLoop::quit()                                        EventLoop.cpp:82
├─ quit_ = true
└─ !isInLoopThread() → wakeup()  // 让阻塞在 epoll_wait 的线程退出循环
```

### ⑧ 线程创建（EventLoopThread / Thread）

```
EventLoopThread::startLoop()                             EventLoopThread.cpp:32
├─ thread_.start()                                       Thread.cpp:27
│   ├─ sem_init; new std::thread(lambda)
│   │   ├─ tid_ = CurrentThread::tid()                   CurrentThread.cpp:9
│   │   ├─ sem_post(&sem)
│   │   └─ func_() → threadFunc()                        EventLoopThread.cpp:48
│   └─ sem_wait(&sem)  // 保证 tid_ 已写入再返回
└─ cond_.wait(loop_ != nullptr)  // 等待子线程把 EventLoop 构造好
```

---

## 13. 整理时发现的实现注意点

按当前工作区代码，和"标准 muduo 预期"存在差异的地方，供后续调试参考：

1. **[Buffer.h:60-63](Buffer.h#L60-L63) `append()` 未更新 `writerIndex_`**：`ensureWritableBytes` + `std::copy` 之后缺少 `writerIndex_ += len;`。会导致 `readFd` 追加 extrabuf、`sendInLoop` 缓存剩余数据后 `readableBytes()` 不增长，发送与读取缓冲逻辑失效。
2. **[Buffer.h:83](Buffer.h#L83) `makeSpace()`**：`size_t readable = readerIndex_;` 应为 `readableBytes()`（`writerIndex_ - readerIndex_`），否则搬移数据长度错误。
3. **[TcpServer.cpp:25](TcpServer.cpp#L25) 构造参数误用**：`acceptor_(new Acceptor(loop, listenAddr, option=kReusePort))` 把 `kReusePort` 赋值给了 `option` 而不是传参；同时 [Acceptor.cpp:25](Acceptor.cpp#L25) 内部写死 `setReusePort(true)`，忽略了构造参数 `reuseport`。
4. **[TcpConnection.cpp:140-145](TcpConnection.cpp#L140-L145) `send()` 跨线程分支**：`std::bind(..., buf.c_str(), buf.size())` 只保存了指针和长度，若 `buf` 是临时对象或调用方随后修改/析构字符串，子线程执行时可能悬空；建议拷贝 `std::string`。另外 `send(const void*, int)` 只声明未实现。
5. **[TcpConnection.cpp:152](TcpConnection.cpp#L152) 生命周期**：`sendInLoop` 的跨线程 bind 绑定的是裸 `this`，未用 `shared_from_this()`，连接在任务执行前销毁会有风险。
6. **[EventLoopThreadPool.cpp:30-32](EventLoopThreadPool.cpp#L30-L32)**：`numThreads_ == 0` 时直接调用 `cb(baseLoop_)`，未判空，空 `ThreadInitCallback` 会抛 `bad_function_call`。
7. **[Acceptor.cpp:41-56](Acceptor.cpp#L41-L56) `handleRead()`**：每次事件只 `accept` 一个连接；LT 模式下通常还会再触发，但更稳妥的写法是循环 `accept` 直到 `EAGAIN`（并处理 `EMFILE`）。
8. **[EventLoop.cpp:26-30](EventLoop.cpp#L26-L30) 初始化列表顺序**：`callingPendingFunctors_` 声明顺序在 `threadId_` 之后，初始化列表写在前面，编译器会有 `-Wreorder` 警告（功能上多为标量初始化，无实质影响）。
9. **未使用字段**：`TcpConnection::reading_`、`EventLoop::looping_` 基本只写不读；`TcpServer::started_` 仅做一次启动保护。
