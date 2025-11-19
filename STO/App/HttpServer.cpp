#include "HttpServer.h"
#include <iostream>
#include <sstream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <algorithm>

HttpServer::HttpServer() 
    : m_port(8001)
    , m_host("0.0.0.0")
    , m_running(false)
{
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
    
    std::cout << "HTTP Server started on " << m_host << ":" << m_port << std::endl;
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
    
    std::cout << "HTTP Server stopped" << std::endl;
}

void HttpServer::registerRoute(const std::string& method, const std::string& path, 
                              std::function<std::string(const std::map<std::string, std::string>&)> handler) {
    std::lock_guard<std::mutex> lock(m_routes_mutex);
    m_routes[method][path] = handler;
}

bool HttpServer::isRunning() const {
    return m_running;
}

std::string HttpServer::getServerInfo() const {
    std::ostringstream oss;
    oss << "HTTP Server running on " << m_host << ":" << m_port;
    return oss.str();
}

void HttpServer::serverLoop() {
    int server_fd, client_fd;
    struct sockaddr_in address;
    int opt = 1;
    int addrlen = sizeof(address);
    
    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) {
        std::cerr << "Socket creation failed" << std::endl;
        return;
    }
    
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &opt, sizeof(opt))) {
        std::cerr << "Setsockopt failed" << std::endl;
        return;
    }
    
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = inet_addr(m_host.c_str());
    address.sin_port = htons(m_port);
    
    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        std::cerr << "Bind failed" << std::endl;
        return;
    }
    
    if (listen(server_fd, 10) < 0) {
        std::cerr << "Listen failed" << std::endl;
        return;
    }
    
    std::cout << "Server listening on " << m_host << ":" << m_port << std::endl;
    
    while (m_running) {
        if ((client_fd = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen)) < 0) {
            if (m_running) {
                std::cerr << "Accept failed" << std::endl;
            }
            continue;
        }

        std::string request;
        request.reserve(65536);
        char buf[8192];
        int n = 0;
        size_t content_len = 0;
        bool have_len = false;
        while ((n = read(client_fd, buf, sizeof(buf))) > 0) {
            request.append(buf, n);
            size_t hdr_end = request.find("\r\n\r\n");
            if (hdr_end != std::string::npos && !have_len) {
                std::string headers = request.substr(0, hdr_end);
                std::istringstream hs(headers);
                std::string hline;
                while (std::getline(hs, hline)) {
                    std::string key = hline;
                    std::transform(key.begin(), key.end(), key.begin(), ::tolower);
                    size_t p = key.find("content-length:");
                    if (p != std::string::npos) {
                        std::string v = hline.substr(p + 15);
                        size_t b = 0, e = v.size();
                        while (b < e && (v[b]==' '||v[b]=='\t' || v[b]=='\r')) ++b;
                        while (e > b && (v[e-1]==' '||v[e-1]=='\t' || v[e-1]=='\r' || v[e-1]=='\n')) --e;
                        if (e > b) {
                            try { content_len = static_cast<size_t>(std::stoul(v.substr(b, e-b))); have_len = true; } catch (...) {}
                        }
                        break;
                    }
                }
            }
            if (have_len) {
                size_t hdr_end = request.find("\r\n\r\n");
                if (hdr_end != std::string::npos) {
                    size_t total_needed = hdr_end + 4 + content_len;
                    if (request.size() >= total_needed) break;
                }
            }
            if (!have_len) {
                if (request.find("\r\n\r\n") != std::string::npos) break;
            }
        }

        if (!request.empty()) {
            std::string response = parseRequest(request);
            send(client_fd, response.c_str(), response.length(), 0);
        }

        close(client_fd);
    }
    
    close(server_fd);
}

std::string HttpServer::parseRequest(const std::string& request) {
    std::istringstream iss(request);
    std::string line;
    
    if (!std::getline(iss, line)) {
        return buildResponse(400, "text/plain", "Bad Request");
    }
    
    std::istringstream line_stream(line);
    std::string method, path, version;
    line_stream >> method >> path >> version;
    
    std::map<std::string, std::string> params;
    size_t query_pos = path.find('?');
    if (query_pos != std::string::npos) {
        std::string query = path.substr(query_pos + 1);
        params = parseQueryString(query);
        path = path.substr(0, query_pos);
    }
    if (method == "POST") {
        size_t hdr_end = request.find("\r\n\r\n");
        if (hdr_end != std::string::npos) {
            std::string body = request.substr(hdr_end + 4);
            if (!body.empty()) {
                auto bparams = parseQueryString(body);
                for (const auto& kv : bparams) params[kv.first] = kv.second;
            }
        }
    }
    
    std::lock_guard<std::mutex> lock(m_routes_mutex);
    auto method_it = m_routes.find(method);
    if (method_it != m_routes.end()) {
        auto path_it = method_it->second.find(path);
        if (path_it != method_it->second.end()) {
            try {
                std::string response_body = path_it->second(params);
                return buildResponse(200, "application/json", response_body);
            } catch (const std::exception& e) {
                std::cerr << "Handler error: " << e.what() << std::endl;
                return buildResponse(500, "text/plain", "Internal Server Error");
            }
        }
    }
    
    if (path == "/health") {
        return buildResponse(200, "application/json", "{\"status\":\"healthy\",\"service\":\"STO\"}");
    }
    
    return buildResponse(404, "text/plain", "Not Found");
}

std::string HttpServer::buildResponse(int status_code, const std::string& content_type, const std::string& body) {
    std::ostringstream oss;
    
    oss << "HTTP/1.1 " << status_code << " ";
    switch (status_code) {
        case 200: oss << "OK"; break;
        case 400: oss << "Bad Request"; break;
        case 404: oss << "Not Found"; break;
        case 500: oss << "Internal Server Error"; break;
        default: oss << "Unknown"; break;
    }
    oss << "\r\n";
    
    oss << "Content-Type: " << content_type << "\r\n";
    oss << "Content-Length: " << body.length() << "\r\n";
    oss << "Connection: close\r\n";
    oss << "\r\n";
    
    oss << body;
    
    return oss.str();
}

std::map<std::string, std::string> HttpServer::parseQueryString(const std::string& query) {
    std::map<std::string, std::string> params;
    std::istringstream iss(query);
    std::string pair;
    
    while (std::getline(iss, pair, '&')) {
        size_t pos = pair.find('=');
        if (pos != std::string::npos) {
            std::string key = urlDecode(pair.substr(0, pos));
            std::string value = urlDecode(pair.substr(pos + 1));
            params[key] = value;
        }
    }
    
    return params;
}

std::string HttpServer::urlDecode(const std::string& str) {
    std::string result;
    for (size_t i = 0; i < str.length(); ++i) {
        if (str[i] == '%' && i + 2 < str.length()) {
            int value;
            std::istringstream iss(str.substr(i + 1, 2));
            if (iss >> std::hex >> value) {
                result += static_cast<char>(value);
                i += 2;
            } else {
                result += str[i];
            }
        } else if (str[i] == '+') {
            result += ' ';
        } else {
            result += str[i];
        }
    }
    return result;
}

