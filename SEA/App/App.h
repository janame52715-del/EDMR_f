#ifndef _APP_H_
#define _APP_H_

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <thread>
#include <atomic>
#include <mutex>

// 前向声明
class SearchService;

class App {
public:
    App();
    ~App();

    bool initialize();
    void run();
    void shutdown();

private:
    std::unique_ptr<SearchService> m_search_service;
    std::atomic<bool> m_running;
    std::thread m_service_thread;
    std::mutex m_mutex;
};

#endif
