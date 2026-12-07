#pragma once

#include <stdint.h>
#include <iostream>

class Timestamp {
public:
    Timestamp();
    // 单参数构造函数, 可能会有隐式转换
    // 加上explicit, 就会强制使用这个函数
    explicit Timestamp(int64_t microSecondsSinceEpoch);

    static Timestamp now();
    std::string toString() const;

private:
    int64_t microSecondsSinceEpoch_;
};


