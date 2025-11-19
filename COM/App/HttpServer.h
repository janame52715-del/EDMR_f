#ifndef COM_HTTP_SERVER_H
#define COM_HTTP_SERVER_H

#include <string>
#include <thread>
#include <atomic>
#include <map>
#include <mutex>
#include <functional>

class HttpServer {
public:
    HttpServer();
    ~HttpServer();

    bool start(int port = 8012, const std::string& host = "0.0.0.0");
    void stop();
    bool isRunning() const;

    void setHandler(std::function<std::string(const std::string& method,
                                              const std::string& path,
                                              const std::map<std::string,std::string>& headers,
                                              const std::string& body)> handler);
    std::map<std::string, std::string> getStatistics() const;

private:
    std::atomic<bool> m_running;
    int m_port;
    std::string m_host;
    std::thread m_server_thread;

    mutable std::mutex m_stats_mutex;
    std::map<std::string, std::string> m_statistics;

    std::function<std::string(const std::string&,
                              const std::string&,
                              const std::map<std::string,std::string>&,
                              const std::string&)> m_handler;

    void serverLoop();
    std::string handleRequest(const std::string& request);
    std::string parseHttpRequest(const std::string& request, std::string& method, std::string& path, std::map<std::string, std::string>& headers, std::string& body);
    std::string createHttpResponse(int status_code, const std::string& content_type, const std::string& body);
    void updateStatistics(const std::string& key, const std::string& value);
};

#endif



