#pragma once

#include <sys/syscall.h>      /* Definition of SYS_* constants */
#include <unistd.h>

/**
 * __thread 指的是 thread local, 也就是每个线程都是一个值
 * __builtin_expect 是惰性初始化, 这是GCC 的分支预测提示
 * __builtin_expect(expr, expected) 告诉编译器"expr 的结果大概率等于 expected" =>
 * (t_cachedTid==0, 0) 意思是 `t_cachedTid ==0` 这个条件大概率是假(0), 即 "大概率已经缓存过了"
 * > 编译器据此把热路径（已缓存，直接返回）放在指令流的前面，把冷路径（需要调 cacheTid()）放到后面。这样 CPU 的分支预测器在绝大多数情况下都能预测正确，流水线不被打断。
 */
namespace CurrentThread {
    extern __thread int t_cachedTid;

    void cacheTid();
    inline int tid() {
        if (__builtin_expect(t_cachedTid == 0, 0)) {
            cacheTid();
        }
        return t_cachedTid;
    }
}