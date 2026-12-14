#pragma once

#include <memory>
#include <functional>

#include "Timestamp.h"

class Buffer;
class TcpConnection;

using TcpConnectionPtr = std::shared_ptr<TcpConnection>;

using ConnectionCallback = std::function<void(const TcpConnectionPtr&)>;
using CloseCallback = std::function<void(const TcpConnectionPtr&)>;
using WriteCompleteCallback = std::function<void(const TcpConnectionPtr&)>;


/**
 * 这里使用 const TcpConnectionPtr&（即 const std::shared_ptr<TcpConnection>&），而不是裸指针 TcpConnection* 或普通引用 TcpConnection&，核心考量是 TcpConnection 的生命周期在 muduo 中是动态且不确定的，必须用共享智能指针来保证回调执行期间对象不被销毁。
 *
 * 防止回调期间对象被销毁（悬空指针)
 * TcpConnection 代表一个 TCP 连接，它的销毁时机不受用户代码控制。用户注册的 MessageCallback 可能在连接即将关闭时被触发。如果传入的是裸指针或引用，在回调执行过程中，连接可能因为其他线程或事件被销毁，导致回调内部访问已释放的内存，直接崩溃。

用 shared_ptr 传递，相当于在回调执行期间临时增加一个引用计数。即使 TcpServer 的 connections_ 容器或用户自己的指针已经释放了该连接，只要这个回调还在执行，shared_ptr 的计数就不为 0，TcpConnection 对象就不会被析构。
 */
using MessageCallback = std::function<
    void(const TcpConnectionPtr&,
        Buffer* buffer,
        Timestamp receiveTime)>;

using HighWaterMarkCallback = std::function<void(const TcpConnectionPtr&, size_t)>;
