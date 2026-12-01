#ifndef UTILS_H
#define UTILS_H


#include <fcntl.h>

class Helpers {
public:
    // 0: success
    // -1: error
    static int setnonblock(int fd) {
        int opt = fcntl(fd, F_GETFL);
        int new_opt = opt | O_NONBLOCK;
        return fcntl(fd, F_SETFL, new_opt);
    }
    /**
     * sockfd: dst fd
     * is_linger:
     *  true:   linger ON
     *  false:  linger OFF
     */
    static int setSocketLinger(int sockfd, bool is_linger) {
        struct linger opt = {
            0, // ON / OFF
            1 // ON 时, 等待second时间
        };
        if (is_linger) {
            opt.l_onoff = 1;
        }
        return setsockopt(sockfd, SOL_SOCKET, SO_LINGER, &opt, sizeof(opt));
    }
    static int setSocketReuseaddr(int sockfd) {
        int opt = 1;
        return setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    }
};

#endif
