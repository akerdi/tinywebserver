
#include <iostream>

#include "webserver002.hpp"
#include "http_conn2.h"
#include "threadpoolv2.h"

int startServer() {
    std::cout << "startServer" << std::endl;

    WebServer002<http_conn, threadpoolv2<http_conn>> server;
    int ret = server.setupAll(18000);
    if (ret != 0) {
        std::cerr << "server setupAll error!" << std::endl;
        return -1;
    }
    server.eventLoop();
    return 0;
}


int main() {
    startServer();
    std::cout << "main exit" << std::endl;
    return 0;
}

