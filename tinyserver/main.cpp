
#include <iostream>

#include "webserver002.hpp"
#include "http_conn2.h"
#include "threadpoolv2.h"

int startServer() {
    std::cout << "startServer..." << std::endl;

    WebServer002<http_conn2, threadpoolv2<http_conn2>> server;
    int port = 18000;
    int ret = server.setupAll(port);
    if (ret != 0) {
        std::cerr << "server setupAll error!" << std::endl;
        return -1;
    }
    std::cout << "port: " << port << std::endl;

    server.eventLoop();
    return 0;
}


int main() {
    startServer();
    std::cout << "main exit" << std::endl;
    return 0;
}

