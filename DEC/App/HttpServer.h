#ifndef HTTPSERVER_H
#define HTTPSERVER_H

#include <string>
#include <functional>
#include <thread>
#include <atomic>
#include <mutex>
#include <map>
#include <vector>

class HttpServer {
public:
    HttpServer();
    ~HttpServer();
    
    // 启动HTTP服务器
    bool start(int port, const std::string& host = "0.0.0.0");
    
    // 停止HTTP服务器
    void stop();
    
    // 检查服务器是否运行
    bool isRunning() const;
    
    // 设置请求处理器
    void setDecryptHandler(std::function<std::string(const std::string&)> handler);
    void setBatchDecryptHandler(std::function<std::string(const std::string&)> handler);
    void setStatisticsHandler(std::function<std::string()> handler);
    void setHealthHandler(std::function<std::string()> handler);
    
    // 获取统计信息
    std::map<std::string, std::string> getStatistics() const;

private:
    // 服务器状态
    std::atomic<bool> m_running;
    std::thread m_server_thread;
    int m_port;
    std::string m_host;
    
    // 请求处理器
    std::function<std::string(const std::string&)> m_decrypt_handler;
    std::function<std::string(const std::string&)> m_batch_decrypt_handler;
    std::function<std::string()> m_statistics_handler;
    std::function<std::string()> m_health_handler;
    
    // 统计信息
    mutable std::mutex m_stats_mutex;
    std::map<std::string, std::string> m_statistics;
    
    // 内部方法
    void serverLoop();
    std::string handleRequest(const std::string& request);
    std::string parseHttpRequest(const std::string& request, std::string& method, std::string& path, std::map<std::string, std::string>& headers, std::string& body);
    std::string createHttpResponse(int status_code, const std::string& content_type, const std::string& body);
    void updateStatistics(const std::string& key, const std::string& value);
    
    // 路由处理
    std::string handleDecryptRequest(const std::string& body);
    std::string handleBatchDecryptRequest(const std::string& body);
    std::string handleStatisticsRequest();
    std::string handleHealthRequest();
};

#endif // HTTPSERVER_H

