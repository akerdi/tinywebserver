# TinyServer

实现一个基础的TinyServer, 内容只与socket 的实现有关, 摒除各种各样的部件, 专注学习socket.

```
Platform: Windows
IDE     : VSCode
Running : WSL-ubuntu
```

## 运行

推荐在 WSL 启动vscode中运行:

1. cp .vscode/launch.example.json .vscode/launch.json
2. cp .vscode/tasks.example.json .vscode/tasks.json
3. 按F5 运行

## 教程

学习基于渐进式, 比如基础的 `WebServer.cpp` 实现最基础的 socket / bind / listen, 将得到的socketfd 加到epoll 中实现Eventloop 循环, 并实现最基础alarm 定时器响应到Eventloop 中.

接下来每个子模块依次往里添加新的功能, 新的特性等.

教程按功能层层递进:

+ [basic](./lesson/tinyserver000.md)
    - 实现服务端socket 配置及最终listen
    - 生成epoll
    - 生成socketpair
    - 服务可以运行
+ [signal](./lesson/tinyserver001.md)
    - 加入信号回调
    - 启动eventloop
    - 埋入dealwith[connection|read|write]
    - 执行timeout - 重新发出SIGALRM 任务
    - 服务运行时, 可以处理SIGALRM 和相关kill 应对处理
+ [accept](./lesson/tinyserver002.md)
    - 实现accept动作 + 对该客户端加入timeout 处理
    - 当客户端连接后, 在TIMESLOT 时间后, 被服务端保护性关闭连接
    - 服务运行带有[连接|TIMESLOT时间后主动断开]的功能
+ [httpv1](./lesson/tinyserver003.md)
    - 实现基础的http任务
    - 读完整后, 将任务送往线程池处理
    - 线程池处理完后, 改为写事件
    - 写事件触发 -> 执行发送任务 -> 改为读事件
    - 服务初步实现http的流程
+ [httpv2](./lesson/tinyserver004.md)
    - 实现完整的读和写事件的处理过程
+ [threadpoolv2](./lesson/tinyserver005.md)
    - 优化线程池设计
    - 实现线程正确析构流程

> 以上为一个简单的服务器设计过程, 用于初步接触Web 服务器的学习和开发.

> 目前留有两个设计上的缺陷: \
> 1. 使用SIGALRM 导致 事件先进EINTR后, 再走到 SIGALRM 回调的 sig_handler 方法走发送 socketpair 的写信号事件, 最后才到 epoll_wait 的socketpair 读事件; \
> 2. httpconn 在不同线程任务中, 导致他的读和写必须不断切换, 外加 ONESHOT 来防止不同线程任务的抢占. \
> \
> 其他优秀的服务器端网络层设计架构采用oneloop per thread.
> 接下来也会带来tiny化后的教程.


## 请我喝杯咖啡

![aliPay-8](.assets/aliPay-8.jpeg)![wechatPay-8](.assets/wechatPay-8.jpeg)



## ref

https://beej-zhcn.netdpi.net/

https://github.com/akerdi/tinywebserver/tree/public

https://github.com/qinguoyi/TinyWebServer
