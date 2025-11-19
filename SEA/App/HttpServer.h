#ifndef _HTTP_SERVER_H_
#define _HTTP_SERVER_H_

#include <string>
#include <functional>
#include <thread>
#include <atomic>
#include <mutex>

class HttpServer {
public:
    using RequestHandler = std::function<std::string(const std::string&)>;
    
    HttpServer();
    ~HttpServer();
    
    bool start(int port);
    void stop();
    bool isRunning() const;
    
    void setSearchHandler(RequestHandler handler);
    void setStatisticsHandler(RequestHandler handler);
    
private:
    void serverLoop();
    std::string handleRequest(const std::string& request);
    std::string parseHttpRequest(const std::string& raw_request);
    std::string createHttpResponse(const std::string& content, int status_code = 200);
    
    std::thread m_server_thread;
    std::atomic<bool> m_running;
    std::atomic<bool> m_should_stop;
    int m_port;
    int m_server_socket;
    
    RequestHandler m_search_handler;
    RequestHandler m_statistics_handler;
    
    mutable std::mutex m_mutex;
};

#endif
