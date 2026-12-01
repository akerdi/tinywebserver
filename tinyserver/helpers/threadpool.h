#pragma once

#include <list>
#include "lock.h"

template<class T>
class threadpool {
public:
    threadpool(): threadpool(8, 10000) {}
    threadpool(int thread_number, int max_requests);
    ~threadpool();
    bool append(T* request);
private:
    static void* worker(void* arg);
    void run();

private:
    int m_max_requests;
    pthread_t* m_threads;
    std::list<T*> m_workqueue;
    locker m_mutex;
    sem m_sem;
};

template<class T>
threadpool<T>::threadpool(int thread_number, int max_requests)
    :m_max_requests(max_requests) {
    if (thread_number <= 0 || max_requests <= 0) {
        throw std::runtime_error("threadpool");
    }
    m_threads = new pthread_t[thread_number];
    if (!m_threads) {
        throw std::runtime_error("new pthread_t");
    }
    for (int i = 0; i < thread_number; i++) {
        if (pthread_create(m_threads + i, NULL, threadpool::worker, this) != 0) {
            delete[] m_threads;
            throw std::runtime_error("pthread_create");
        }
        if (pthread_detach(m_threads[i]) != 0) {
            delete[] m_threads;
            throw std::runtime_error("pthread_detach");
        }
    }
}
template<class T>
threadpool<T>::~threadpool() {
    if (m_threads) {
        delete[] m_threads;
    }
}
template<class T>
bool threadpool<T>::append(T* request) {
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
void* threadpool<T>::worker(void* arg) {
    threadpool<T>* that = (threadpool<T>*)arg;
    that->run();
    return nullptr;
}
template<class T>
void threadpool<T>::run() {
    while (true) {
        m_sem.wait();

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
