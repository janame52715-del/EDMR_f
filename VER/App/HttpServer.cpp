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
    , m_port(8011)
    , m_host("0.0.0.0")
{
    m_statistics["total_requests"] = "0";
    m_statistics["successful_requests"] = "0";
    m_statistics["failed_requests"] = "0";
}

HttpServer::~HttpServer() {
    stop();
}

bool HttpServer::start(int port, const std::string& host) {
    if (m_running) return true;
    m_port = port; m_host = host; m_running = true;
    m_server_thread = std::thread(&HttpServer::serverLoop, this);
    std::cout << "VER HTTP server started on " << m_host << ":" << m_port << std::endl;
    return true;
}

void HttpServer::stop() {
    if (!m_running) return;
    m_running = false;
    if (m_server_thread.joinable()) m_server_thread.join();
}

bool HttpServer::isRunning() const { return m_running; }

void HttpServer::setHandler(std::function<std::string(const std::string&, const std::string&, const std::map<std::string,std::string>&, const std::string&)> handler) {
    m_handler = handler;
}

std::map<std::string, std::string> HttpServer::getStatistics() const {
    std::lock_guard<std::mutex> lock(m_stats_mutex);
    return m_statistics;
}

void HttpServer::serverLoop() {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == 0) { std::cerr << "VER: socket create failed\n"; return; }
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &opt, sizeof(opt));
    struct sockaddr_in address; address.sin_family = AF_INET; address.sin_addr.s_addr = inet_addr(m_host.c_str()); address.sin_port = htons(m_port);
    if (bind(server_fd, (struct sockaddr*)&address, sizeof(address)) < 0) { std::cerr << "VER: bind failed\n"; close(server_fd); return; }
    if (listen(server_fd, 32) < 0) { std::cerr << "VER: listen failed\n"; close(server_fd); return; }
    while (m_running) {
        struct sockaddr_in client_address; socklen_t client_len = sizeof(client_address);
        int client_socket = accept(server_fd, (struct sockaddr*)&client_address, &client_len);
        if (client_socket < 0) continue;
        std::string request; request.reserve(8192);
        char buf[4096]; int n = read(client_socket, buf, sizeof(buf));
        if (n > 0) {
            request.append(buf, n);
            size_t header_end = request.find("\r\n\r\n");
            long content_len = -1;
            if (header_end != std::string::npos) {
                size_t pos = request.find("Content-Length:");
                if (pos != std::string::npos && pos < header_end) {
                    size_t line_end = request.find("\r\n", pos);
                    std::string line = request.substr(pos, (line_end==std::string::npos?request.size():line_end) - pos);
                    std::string digits; for (char c: line) if (c>='0'&&c<='9') digits.push_back(c);
                    if (!digits.empty()) { try { content_len = std::stol(digits); } catch(...) { content_len = -1; } }
                }
            }
            if (content_len >= 0 && header_end != std::string::npos) {
                size_t body_start = header_end + 4;
                while ((long)(request.size() - body_start) < content_len) {
                    int m = read(client_socket, buf, sizeof(buf));
                    if (m <= 0) break;
                    request.append(buf, m);
                }
            } else {
                // 无 Content-Length：仅确保读取到完整的请求头即可，避免阻塞等待不存在的请求体
                while (header_end == std::string::npos) {
                    int m = read(client_socket, buf, sizeof(buf));
                    if (m <= 0) break;
                    request.append(buf, m);
                    header_end = request.find("\r\n\r\n");
                    if (m < (int)sizeof(buf)) break;
                }
            }
            std::string response = handleRequest(request);
            send(client_socket, response.c_str(), response.size(), 0);
        }
        close(client_socket);
    }
    close(server_fd);
}

std::string HttpServer::handleRequest(const std::string& request) {
    updateStatistics("total_requests", std::to_string(std::stoi(m_statistics["total_requests"]) + 1));
    try {
        std::string method, path, body; std::map<std::string,std::string> headers;
        parseHttpRequest(request, method, path, headers, body);
        // 始终返回规范的 HTTP 响应头，m_handler 仅返回 JSON 负载
        std::string payload;
        if (m_handler) payload = m_handler(method, path, headers, body);
        else payload = "{\"error\":\"handler not set\"}";
        std::string out = createHttpResponse(200, "application/json", payload);
        updateStatistics("successful_requests", std::to_string(std::stoi(m_statistics["successful_requests"]) + 1));
        return out;
    } catch(...) {
        updateStatistics("failed_requests", std::to_string(std::stoi(m_statistics["failed_requests"]) + 1));
        return createHttpResponse(500, "application/json", "{\"error\":\"internal\"}");
    }
}

std::string HttpServer::parseHttpRequest(const std::string& request, std::string& method, std::string& path, std::map<std::string, std::string>& headers, std::string& body) {
    std::istringstream ss(request); std::string line;
    if (std::getline(ss, line)) { std::istringstream ls(line); std::string version; ls >> method >> path >> version; }
    while (std::getline(ss, line) && line != "\r") {
        size_t pos = line.find(':'); if (pos != std::string::npos) {
            std::string key = line.substr(0,pos); std::string value = line.substr(pos+1);
            key.erase(0, key.find_first_not_of(" \t")); key.erase(key.find_last_not_of(" \t") + 1);
            value.erase(0, value.find_first_not_of(" \t")); value.erase(value.find_last_not_of(" \t\r") + 1);
            headers[key] = value;
        }
    }
    body.clear(); char c; while (ss.get(c)) body += c;
    return method;
}

std::string HttpServer::createHttpResponse(int status_code, const std::string& content_type, const std::string& body) {
    std::ostringstream r;
    r << "HTTP/1.1 " << status_code << " " << (status_code==200?"OK":(status_code==404?"Not Found":"Internal")) << "\r\n";
    r << "Content-Type: " << content_type << "\r\n";
    r << "Content-Length: " << body.size() << "\r\n";
    r << "Connection: close\r\n\r\n";
    r << body;
    return r.str();
}

void HttpServer::updateStatistics(const std::string& key, const std::string& value) {
    std::lock_guard<std::mutex> lock(m_stats_mutex);
    m_statistics[key] = value;
}


