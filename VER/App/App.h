#ifndef VER_APP_H
#define VER_APP_H

#include <memory>
#include <string>

class HttpServer;
class VerifyService;

class VerApp {
public:
	VerApp();
	~VerApp();

	bool initialize(const std::string& config_path = "config.ini");
	bool start();
	void stop();

private:
	std::unique_ptr<HttpServer> m_http;
	std::unique_ptr<VerifyService> m_service;
	int m_port = 8010;
	std::string m_host = "0.0.0.0";
};

#endif // VER_APP_H


