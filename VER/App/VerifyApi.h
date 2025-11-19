#ifndef VER_VERIFY_API_H
#define VER_VERIFY_API_H

#include "HttpServer.h"
#include "VerifyService.h"
#include <memory>

class VerifyApi {
public:
    VerifyApi();
    ~VerifyApi();

    bool start(int port = 8011, const std::string& host = "0.0.0.0");
    void stop();

private:
    std::unique_ptr<HttpServer> m_http;
    std::unique_ptr<VerifyService> m_service;

    std::string handle(const std::string& method,
                       const std::string& path,
                       const std::map<std::string,std::string>& headers,
                       const std::string& body);
    static std::string ok(const std::string& data);
    static std::string err(const std::string& msg);
    static std::string escape(const std::string& s);
    static std::string jsonArray(const std::vector<std::string>& v);
};

#endif


