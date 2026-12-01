# Tiny server 005

上面我们已经实现相关功能, 我们进一步优化代码.

第一步我们从threadpool 释放内存开始:

## 正确关闭所有线程

在另一个控制台执行

        kill -TERM `pgrep -f tinyserver`

这样会发送SIGTERM 到程序中. 因为我们已经设置接收 `addsig(SIGTERM, sig_handler, false);` 那么他会进入epoll_wait 中, 并将 eventloop 关闭, 退出我们的socket 程序, 然后就会进入析构函数.

我们threadpool 的析构只是把new 出来的pthread_t 句柄放了, 但是线程早已经启动, 还在轮询, 还在 sem_wait 中.

```diff
// @-threadpool.h
template<class T>
class threadpool {
    ...
private:
    ...
-   T* m_threads;
+   std::vector<pthread_t> m_threads;
+   std::atomic<bool> m_stop{false};
}
```

### 裸指针 改为RAII

裸指针释放没必要自己管理, 使用 std::vector 去管理.

那构造 时, 需要动态分配呢? 可以使用vector 的resize 来扩大指定大小:

```diff
template<class T>
threadpool2<T>::threadpool2(int thread_number, int max_requests)
    :m_thread_number(thread_number), m_max_requests(max_requests) {
    ...
-   m_threads = new pthread_t[thread_number];
+   m_threads.resize(thread_number);
    ...
```

### mutex VS atomic

使用pthread_mutex 的场景, 是一组操作/一组变量整体不被其他线程穿插判别; 而只要一个变量的读写原子性, 那么使用 std::atomic<bool> m_stop{false} 正合适.

接着在 threadpool<T>::run 中, m_sem.wait 解开后, 第一时间判别是否当前应该break:

```cpp
template<class T>
void threadpool<T>::run() {
    while (true) {
        m_sem.wait();
        if (m_stop) {
            break;
        }
        ...
    }
}
```

这个run 是多线程, 不只需一个变量保证原子性, 而不像下边的一组数据, 如 m_workqueue / m_workque.front / m_workqueue.pop_front 等一组操作同时在一个线程中满足原子性.

### 析构函数中设置 m_stop = true

```cpp
template<class T>
threadpool<T>::~threadpool() {
    std::cout << "threadpool::~threadpool() start" << std::endl;
    m_stop = true;
    for (int i = 0; i < m_thread_number; i++) {
        m_sem.post();
    }
    for (int i = 0; i < m_thread_number; ++i) {
        pthread_join(m_threads[i], nullptr);
    }
    std::cout << "threadpool::~threadpool() end" << std::endl;
    // m_threads 由系统自动释放
}
```

析构函数中, 首先确认退出m_stop 状态, 然后需要告诉所有线程当前的状态, 然后最后, 保证将线程在析构中实现等待在当前线程上下文中.

1. m_stop = true
2. 通知所有线程一遍, 不管走没走
3. 让线程释放保留在当前上下文中

## 总结

以上解决了线程回收的需求, 同时解决裸指针问题.

调用:

```cpp
WebServer002<http_conn, threadpool2<http_conn>> server;
```
