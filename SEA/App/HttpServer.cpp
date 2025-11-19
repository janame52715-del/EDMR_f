#include "HttpServer.h"
#include <iostream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <sstream>

HttpServer::HttpServer() 
    : m_running(false), m_should_stop(false), m_port(0), m_server_socket(-1) {
}

HttpServer::~HttpServer() {
    stop();
}

bool HttpServer::start(int port) {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    if (m_running) {
        return true;
    }
    
    m_port = port;
    m_should_stop = false;
    
    // 创建socket
    m_server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (m_server_socket < 0) {
        std::cerr << "Failed to create socket" << std::endl;
        return false;
    }
    
    // 设置socket选项
    int opt = 1;
    if (setsockopt(m_server_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        std::cerr << "Failed to set socket options" << std::endl;
        close(m_server_socket);
        return false;
    }
    
    // 绑定地址
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port);
    
    if (bind(m_server_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        std::cerr << "Failed to bind to port " << port << std::endl;
        close(m_server_socket);
        return false;
    }
    
    // 开始监听
    if (listen(m_server_socket, 10) < 0) {
        std::cerr << "Failed to listen on port " << port << std::endl;
        close(m_server_socket);
        return false;
    }
    
    m_running = true;
    m_server_thread = std::thread(&HttpServer::serverLoop, this);
    
    std::cout << "HTTP server started on port " << port << std::endl;
    return true;
}

void HttpServer::stop() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_running) {
            return;
        }
        
        m_should_stop = true;
    }
    
    if (m_server_thread.joinable()) {
        m_server_thread.join();
    }
    
    if (m_server_socket >= 0) {
        close(m_server_socket);
        m_server_socket = -1;
    }
    
    m_running = false;
    std::cout << "HTTP server stopped" << std::endl;
}

bool HttpServer::isRunning() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_running;
}

void HttpServer::setSearchHandler(RequestHandler handler) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_search_handler = handler;
}

void HttpServer::setStatisticsHandler(RequestHandler handler) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_statistics_handler = handler;
}

void HttpServer::serverLoop() {
    while (!m_should_stop) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        
        int client_socket = accept(m_server_socket, (struct sockaddr*)&client_addr, &client_len);
        if (client_socket < 0) {
            if (!m_should_stop) {
                std::cerr << "Failed to accept client connection" << std::endl;
            }
            continue;
        }
        
        // 处理客户端请求
        char buffer[4096];
        int bytes_received = recv(client_socket, buffer, sizeof(buffer) - 1, 0);
        if (bytes_received > 0) {
            buffer[bytes_received] = '\0';
            std::string request(buffer);
            
            std::string response = handleRequest(request);
            send(client_socket, response.c_str(), response.length(), 0);
        }
        
        close(client_socket);
    }
}

std::string HttpServer::handleRequest(const std::string& request) {
    std::string path = parseHttpRequest(request);
    
    std::string response_body;
    
    if (path == "/search") {
        if (m_search_handler) {
            response_body = m_search_handler(request);
        } else {
            response_body = "{\"error\":\"Search handler not set\"}";
        }
    } else if (path == "/statistics") {
        if (m_statistics_handler) {
            response_body = m_statistics_handler(request);
        } else {
            response_body = "{\"error\":\"Statistics handler not set\"}";
        }
    } else if (path == "/health") {
        response_body = "{\"status\":\"healthy\",\"service\":\"SEA\"}";
    } else {
        response_body = "{\"error\":\"Not found\"}";
    }
    
    return createHttpResponse(response_body);
}

std::string HttpServer::parseHttpRequest(const std::string& raw_request) {
    std::istringstream request_stream(raw_request);
    std::string line;
    if (std::getline(request_stream, line)) {
        std::istringstream line_stream(line);
        std::string method, path, version;
        if (line_stream >> method >> path >> version) {
            // 去除查询串，保证路由匹配使用纯路径
            size_t qpos = path.find('?');
            if (qpos != std::string::npos) {
                path = path.substr(0, qpos);
            }
            return path;
        }
    }
    return "/";
}

std::string HttpServer::createHttpResponse(const std::string& content, int status_code) {
    std::ostringstream response;
    
    response << "HTTP/1.1 " << status_code << " OK\r\n";
    response << "Content-Type: application/json\r\n";
    response << "Content-Length: " << content.length() << "\r\n";
    response << "Access-Control-Allow-Origin: *\r\n";
    response << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n";
    response << "Access-Control-Allow-Headers: Content-Type\r\n";
    response << "Connection: close\r\n";
    response << "\r\n";
    response << content;
    
    return response.str();
}

