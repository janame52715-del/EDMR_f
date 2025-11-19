#include "App.h"
#include "SearchService.h"
#include <iostream>
#include <signal.h>
#include <unistd.h>

// 全局变量用于信号处理
static std::atomic<bool> g_running(true);

// 信号处理函数
void signalHandler(int signal) {
    (void)signal;  // 避免未使用参数警告
    g_running = false;
}

App::App() : m_running(false) {
}

App::~App() {
    shutdown();
}

bool App::initialize() {
    try {
        m_search_service = std::unique_ptr<SearchService>(new SearchService());
        
        if (!m_search_service->initialize()) {
            std::cerr << "Failed to initialize search service" << std::endl;
            return false;
        }
        
        std::cout << "SEA App initialized successfully" << std::endl;
        return true;
        
    } catch (const std::exception& e) {
        std::cerr << "App initialization failed: " << e.what() << std::endl;
        return false;
    }
}

void App::run() {
    if (!m_search_service) {
        std::cerr << "Search service not initialized" << std::endl;
        return;
    }
    
    m_running = true;
    
    // 设置信号处理
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    
    std::cout << "SEA App started. Press Ctrl+C to stop." << std::endl;
    
    // 启动HTTP服务器（使用 SearchService 内部端口设置）
    m_search_service->startHttpServer(8082);
    
    // 主循环
    while (m_running && g_running) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    
    std::cout << "SEA App shutting down..." << std::endl;
    shutdown();
}

void App::shutdown() {
    if (m_search_service) {
        m_search_service->shutdown();
        m_search_service.reset();
    }
    m_running = false;
}

int main(int argc, char* argv[]) {
    (void)argc;  // 避免未使用参数警告
    (void)argv;  // 避免未使用参数警告
    
    App app;
    
    if (!app.initialize()) {
        std::cerr << "Failed to initialize SEA App" << std::endl;
        return 1;
    }
    
    app.run();
    
    return 0;
}

