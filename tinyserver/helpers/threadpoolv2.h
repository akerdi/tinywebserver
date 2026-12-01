#pragma once

#include <list>
#include <atomic>
#include <vector>
#include "lock.h"

template<class T>
class threadpoolv2 {
public:
    threadpoolv2(): threadpoolv2(8, 10000) {}
    threadpoolv2(int thread_number, int max_requests);
    ~threadpoolv2();
    bool append(T* request);
private:
    static void* worker(void* arg);
    void run();

private:
    int m_thread_number, m_max_requests;
    std::vector<pthread_t> m_threads;
    std::list<T*> m_workqueue;
    locker m_mutex;
    sem m_sem;
    std::atomic<bool> m_stop{false};
};

template<class T>
threadpoolv2<T>::threadpoolv2(int thread_number, int max_requests)
    :m_thread_number(thread_number), m_max_requests(max_requests) {
    if (thread_number <= 0 || max_requests <= 0) {
        throw std::runtime_error("threadpoolv2");
    }
    m_threads.resize(thread_number);
    for (int i = 0; i < thread_number; i++) {
        if (pthread_create(&m_threads[i], NULL, threadpoolv2::worker, this) != 0) {
            throw std::runtime_error("pthread_create");
        }
    }
}
template<class T>
threadpoolv2<T>::~threadpoolv2() {
    std::cout << "threadpoolv2::~threadpoolv2() start" << std::endl;
    m_stop = true;
    for (int i = 0; i < m_thread_number; i++) {
        m_sem.post();
    }
    for (int i = 0; i < m_thread_number; ++i) {
        pthread_join(m_threads[i], nullptr);
    }
    std::cout << "threadpoolv2::~threadpoolv2() end" << std::endl;
}
template<class T>
bool threadpoolv2<T>::append(T* request) {
    m_mutex.lock();
    if (m_workqueue.size() >= m_max_requests) {
        m_mutex.unlock();
        return false;
    }
    m_workqueue.push_back(request);
    m_mutex.unlock();

    m_sem.post();
    return true;
}
template<class T>
void* threadpoolv2<T>::worker(void* arg) {
    threadpoolv2<T>* that = (threadpoolv2<T>*)arg;
    that->run();
    return nullptr;
}
template<class T>
void threadpoolv2<T>::run() {
    while (true) {
        m_sem.wait();
        if (m_stop.load()) {
            break;
        }

        m_mutex.lock();
        if (m_workqueue.empty()) {
            m_mutex.unlock();
            continue;
        }
        T* request = m_workqueue.front();
        m_workqueue.pop_front();
        m_mutex.unlock();

        if (!request) {
            continue;
        }
        request->process();
    }
}
