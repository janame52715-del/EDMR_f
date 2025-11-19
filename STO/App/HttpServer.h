#ifndef HTTPSERVER_H
#define HTTPSERVER_H

#include <string>
#include <map>
#include <functional>
#include <thread>
#include <atomic>
#include <mutex>
#include <condition_variable>

class HttpServer {
public:
    HttpServer();
    ~HttpServer();
    
    bool start(int port = 8001, const std::string& host = "0.0.0.0");
    
    void stop();
    
    void registerRoute(const std::string& method, const std::string& path, 
                      std::function<std::string(const std::map<std::string, std::string>&)> handler);
    
    bool isRunning() const;
    
    std::string getServerInfo() const;

private:
    int m_port;
    std::string m_host;
    std::atomic<bool> m_running;
    std::thread m_server_thread;
    
    std::map<std::string, std::map<std::string, std::function<std::string(const std::map<std::string, std::string>&)>>> m_routes;
    mutable std::mutex m_routes_mutex;
    
    void serverLoop();
    std::string parseRequest(const std::string& request);
    std::string buildResponse(int status_code, const std::string& content_type, const std::string& body);
    std::map<std::string, std::string> parseQueryString(const std::string& query);
    std::string urlDecode(const std::string& str);
};

#endif // HTTPSERVER_H
