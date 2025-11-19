#include "HttpServer.h"
#include <iostream>
#include <sstream>
#include <algorithm>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <arpa/inet.h>

HttpServer::HttpServer() 
    : m_running(false)
    , m_port(8003)
    , m_host("0.0.0.0")
{
    // 初始化统计信息
    m_statistics["total_requests"] = "0";
    m_statistics["successful_requests"] = "0";
    m_statistics["failed_requests"] = "0";
    m_statistics["decrypt_requests"] = "0";
    m_statistics["batch_decrypt_requests"] = "0";
    m_statistics["statistics_requests"] = "0";
    m_statistics["health_requests"] = "0";
}

HttpServer::~HttpServer() {
    stop();
}

bool HttpServer::start(int port, const std::string& host) {
    if (m_running) {
        return true;
    }
    
    m_port = port;
    m_host = host;
    m_running = true;
    
    m_server_thread = std::thread(&HttpServer::serverLoop, this);
    
    std::cout << "HTTP server started on " << m_host << ":" << m_port << std::endl;
    return true;
}

void HttpServer::stop() {
    if (!m_running) {
        return;
    }
    
    m_running = false;
    
    if (m_server_thread.joinable()) {
        m_server_thread.join();
    }
    
    std::cout << "HTTP server stopped" << std::endl;
}

bool HttpServer::isRunning() const {
    return m_running;
}

void HttpServer::setDecryptHandler(std::function<std::string(const std::string&)> handler) {
    m_decrypt_handler = handler;
}

void HttpServer::setBatchDecryptHandler(std::function<std::string(const std::string&)> handler) {
    m_batch_decrypt_handler = handler;
}

void HttpServer::setStatisticsHandler(std::function<std::string()> handler) {
    m_statistics_handler = handler;
}

void HttpServer::setHealthHandler(std::function<std::string()> handler) {
    m_health_handler = handler;
}

std::map<std::string, std::string> HttpServer::getStatistics() const {
    std::lock_guard<std::mutex> lock(m_stats_mutex);
    return m_statistics;
}

void HttpServer::serverLoop() {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == 0) {
        std::cerr << "Failed to create socket" << std::endl;
        return;
    }
    
    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &opt, sizeof(opt))) {
        std::cerr << "Failed to set socket options" << std::endl;
        close(server_fd);
        return;
    }
    
    struct sockaddr_in address;
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = inet_addr(m_host.c_str());
    address.sin_port = htons(m_port);
    
    if (bind(server_fd, (struct sockaddr*)&address, sizeof(address)) < 0) {
        std::cerr << "Failed to bind to port " << m_port << std::endl;
        close(server_fd);
        return;
    }
    
    if (listen(server_fd, 10) < 0) {
        std::cerr << "Failed to listen on port " << m_port << std::endl;
        close(server_fd);
        return;
    }
    
    std::cout << "HTTP server listening on " << m_host << ":" << m_port << std::endl;
    
    while (m_running) {
        struct sockaddr_in client_address;
        socklen_t client_len = sizeof(client_address);
        
        int client_socket = accept(server_fd, (struct sockaddr*)&client_address, &client_len);
        if (client_socket < 0) {
            if (m_running) {
                std::cerr << "Failed to accept connection" << std::endl;
            }
            continue;
        }
        
        // 读取请求（支持 Content-Length，避免大请求被截断）
        std::string request;
        request.reserve(8192);
        char buffer[4096];
        int bytes_read = 0;
        // 第一次读取
        bytes_read = read(client_socket, buffer, sizeof(buffer));
        if (bytes_read > 0) {
            request.append(buffer, bytes_read);
            // 尝试解析 Content-Length
            size_t header_end = request.find("\r\n\r\n");
            long content_len = -1;
            if (header_end != std::string::npos) {
                // 查找 Content-Length 头
                size_t pos = request.find("Content-Length:");
                if (pos != std::string::npos && pos < header_end) {
                    size_t line_end = request.find("\r\n", pos);
                    std::string line = request.substr(pos, (line_end==std::string::npos?request.size():line_end) - pos);
                    // 提取数字
                    std::string digits;
                    for (char c : line) if (c>='0' && c<='9') digits.push_back(c);
                    if (!digits.empty()) { try { content_len = std::stol(digits); } catch(...) { content_len = -1; } }
                }
            }
            // 若已知 Content-Length 且未读满，则继续读取
            if (content_len >= 0 && header_end != std::string::npos) {
                size_t body_start = header_end + 4;
                while ((long)(request.size() - body_start) < content_len) {
                    int n = read(client_socket, buffer, sizeof(buffer));
                    if (n <= 0) break;
                    request.append(buffer, n);
                }
            } else {
                // 未知长度：尽力多读几次直到小于缓冲区
                while (true) {
                    int n = read(client_socket, buffer, sizeof(buffer));
                    if (n <= 0) break;
                    request.append(buffer, n);
                    if (n < (int)sizeof(buffer)) break;
                }
            }
            std::string response = handleRequest(request);
            // 发送响应
            send(client_socket, response.c_str(), response.length(), 0);
        }
        
        close(client_socket);
    }
    
    close(server_fd);
}

std::string HttpServer::handleRequest(const std::string& request) {
    updateStatistics("total_requests", std::to_string(std::stoi(m_statistics["total_requests"]) + 1));
    
    try {
        std::string method, path, body;
        std::map<std::string, std::string> headers;
        
        parseHttpRequest(request, method, path, headers, body);
        
        std::string response;
        
        if (path == "/decrypt" && method == "POST") {
            response = handleDecryptRequest(body);
            updateStatistics("decrypt_requests", std::to_string(std::stoi(m_statistics["decrypt_requests"]) + 1));
        } else if (path == "/batch-decrypt" && method == "POST") {
            response = handleBatchDecryptRequest(body);
            updateStatistics("batch_decrypt_requests", std::to_string(std::stoi(m_statistics["batch_decrypt_requests"]) + 1));
        } else if (path == "/statistics" && method == "GET") {
            response = handleStatisticsRequest();
            updateStatistics("statistics_requests", std::to_string(std::stoi(m_statistics["statistics_requests"]) + 1));
        } else if (path == "/health" && method == "GET") {
            response = handleHealthRequest();
            updateStatistics("health_requests", std::to_string(std::stoi(m_statistics["health_requests"]) + 1));
        } else {
            response = createHttpResponse(404, "application/json", "{\"error\":\"Not found\"}");
        }
        
        updateStatistics("successful_requests", std::to_string(std::stoi(m_statistics["successful_requests"]) + 1));
        return response;
        
    } catch (const std::exception& e) {
        updateStatistics("failed_requests", std::to_string(std::stoi(m_statistics["failed_requests"]) + 1));
        return createHttpResponse(500, "application/json", "{\"error\":\"Internal server error\"}");
    }
}

std::string HttpServer::parseHttpRequest(const std::string& request, std::string& method, std::string& path, std::map<std::string, std::string>& headers, std::string& body) {
    std::istringstream stream(request);
    std::string line;
    
    // 解析请求行
    if (std::getline(stream, line)) {
        std::istringstream line_stream(line);
        line_stream >> method >> path;
    }
    
    // 解析头部
    while (std::getline(stream, line) && line != "\r") {
        size_t pos = line.find(':');
        if (pos != std::string::npos) {
            std::string key = line.substr(0, pos);
            std::string value = line.substr(pos + 1);
            
            // 去除空格
            key.erase(0, key.find_first_not_of(" \t"));
            key.erase(key.find_last_not_of(" \t") + 1);
            value.erase(0, value.find_first_not_of(" \t"));
            value.erase(value.find_last_not_of(" \t\r") + 1);
            
            headers[key] = value;
        }
    }
    
    // 读取请求体
    body.clear();
    char c;
    while (stream.get(c)) {
        body += c;
    }
    
    return method;
}

std::string HttpServer::createHttpResponse(int status_code, const std::string& content_type, const std::string& body) {
    std::ostringstream response;
    
    response << "HTTP/1.1 " << status_code << " ";
    switch (status_code) {
        case 200: response << "OK"; break;
        case 404: response << "Not Found"; break;
        case 500: response << "Internal Server Error"; break;
        default: response << "Unknown"; break;
    }
    response << "\r\n";
    
    response << "Content-Type: " << content_type << "\r\n";
    response << "Content-Length: " << body.length() << "\r\n";
    response << "Connection: close\r\n";
    response << "\r\n";
    response << body;
    
    return response.str();
}

void HttpServer::updateStatistics(const std::string& key, const std::string& value) {
    std::lock_guard<std::mutex> lock(m_stats_mutex);
    m_statistics[key] = value;
}

std::string HttpServer::handleDecryptRequest(const std::string& body) {
    if (m_decrypt_handler) {
        return createHttpResponse(200, "application/json", m_decrypt_handler(body));
    } else {
        return createHttpResponse(500, "application/json", "{\"error\":\"Decrypt handler not set\"}");
    }
}

std::string HttpServer::handleBatchDecryptRequest(const std::string& body) {
    if (m_batch_decrypt_handler) {
        return createHttpResponse(200, "application/json", m_batch_decrypt_handler(body));
    } else {
        return createHttpResponse(500, "application/json", "{\"error\":\"Batch decrypt handler not set\"}");
    }
}

std::string HttpServer::handleStatisticsRequest() {
    if (m_statistics_handler) {
        return createHttpResponse(200, "application/json", m_statistics_handler());
    } else {
        return createHttpResponse(500, "application/json", "{\"error\":\"Statistics handler not set\"}");
    }
}

std::string HttpServer::handleHealthRequest() {
    if (m_health_handler) {
        return createHttpResponse(200, "application/json", m_health_handler());
    } else {
        return createHttpResponse(200, "application/json", "{\"status\":\"healthy\",\"service\":\"DEC\"}");
    }
}

