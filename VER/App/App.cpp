#include "HttpServer.h"
#include "VerifyApi.h"
#include <iostream>
#include <unistd.h>

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    std::cout << "VER Verify Service starting..." << std::endl;
    VerifyApi api;
    if (!api.start(8011, "0.0.0.0")) {
        std::cerr << "Failed to start VER service" << std::endl;
        return 1;
    }
    std::cout << "VER service is running at 0.0.0.0:8011" << std::endl;
    // 简单阻塞
    while (true) { ::sleep(1); }
    return 0;
}

