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

请阅览 [lesson](./lesson)

## 请我喝杯咖啡

![aliPay-8](.assets/aliPay-8.jpeg)![wechatPay-8](.assets/wechatPay-8.jpeg)



## ref

https://beej-zhcn.netdpi.net/

https://github.com/akerdi/tinywebserver/tree/public

https://github.com/qinguoyi/TinyWebServer
