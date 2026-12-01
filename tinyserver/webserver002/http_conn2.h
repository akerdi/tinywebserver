#pragma once

#include "http_conn.h"

class http_conn2: public http_conn {
public:
    bool read();
    void process();
    bool write();

private:
    bool m_is_keep_alive = false;
    // 记录已经写了多少byte, 确保全部写完
    int m_write_count;
};
