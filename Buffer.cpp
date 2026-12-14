#include "Buffer.h"

#include <sys/uio.h>
#include <unistd.h>

/**
 * 从fd上读取数据 Poller 工作在LT 模式
 * Buffer缓冲区是有大小的!
 * 但是从fd上读数据的时候, 却不知道tcp数据最终大小
 */
ssize_t Buffer::readFd(int fd, int* saveErrno) {
    char extrabuf[65536] = {0};
    struct iovec vec[2];
    const size_t writable = writableBytes();
    vec[0].iov_base = begin() + writerIndex_;
    vec[0].iov_len = writable;

    vec[1].iov_base = extrabuf;
    vec[1].iov_len = sizeof(extrabuf);

    // 如果可用空间 < 64kb, 就用两个iovec, 让readv 先填Buffer的writable 大小, 再填写extrabuf
    const int iovcnt = (writable < sizeof(extrabuf)) ? 2 : 1;
    const ssize_t n = ::readv(fd, vec, iovcnt);
    if (n < 0) {
        *saveErrno = errno;
    } else if (n <= writable) {
        writerIndex_ += n;
    } else {
        writerIndex_ = buffer_.size();
        append(extrabuf, n - writable);
    }

    return n;
}

ssize_t Buffer::writeFd(int fd, int* saveErrno) {
    ssize_t n = ::write(fd, peek(), readableBytes());
    if (n  < 0) {
        *saveErrno = errno;
    }
    return n;
}
