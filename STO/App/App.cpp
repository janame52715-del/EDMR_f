#include "App.h"
#include "StorageService.h"
#include "StorageApi.h"
#include <iostream>
#include <signal.h>
#include <unistd.h>
#include <fstream>

App* g_app = nullptr;

void signalHandler(int signal) {
    if (g_app) {
        std::cout << "Received signal " << signal << ", shutting down..." << std::endl;
        g_app->shutdown();
    }
}

App::App() : storage_service_(nullptr), storage_api_(nullptr), is_running_(false), port_(8001), max_connections_(100) {
    g_app = this;
}

App::~App() {
    shutdown();
}

bool App::initialize() {
    std::cout << "Initializing STO Storage Service..." << std::endl;
    
    if (!loadConfig()) {
        std::cerr << "Failed to load configuration" << std::endl;
        return false;
    }
    
    storage_service_ = std::make_unique<StorageService>();
    if (!storage_service_->initialize(storage_path_, port_, max_connections_)) {
        std::cerr << "Failed to initialize storage service" << std::endl;
        return false;
    }
    
    storage_api_ = std::make_unique<StorageApi>();
    if (!storage_api_->initialize(port_)) {
        std::cerr << "Failed to initialize storage API" << std::endl;
        return false;
    }
    
    setupSignalHandlers();
    
    std::cout << "STO Storage Service initialized successfully" << std::endl;
    std::cout << "Storage path: " << storage_path_ << std::endl;
    std::cout << "Port: " << port_ << std::endl;
    
    return true;
}

void App::run() {
    if (!storage_service_) {
        std::cerr << "Storage service not initialized" << std::endl;
        return;
    }
    
    is_running_ = true;
    std::cout << "Starting STO Storage Service..." << std::endl;
    
    storage_service_->start();
    
    if (!storage_api_->start()) {
        std::cerr << "Failed to start storage API" << std::endl;
        return;
    }
    
    while (is_running_) {
        sleep(1);
    }
    
    std::cout << "STO Storage Service stopped" << std::endl;
}

void App::shutdown() {
    if (is_running_) {
        is_running_ = false;
        
        if (storage_api_) {
            storage_api_->stop();
        }
        
        if (storage_service_) {
            storage_service_->stop();
        }
    }
}

bool App::loadConfig() {
    storage_path_ = "/tmp/sto_data";
    port_ = 8001;
    max_connections_ = 100;

    std::ifstream config_file("config.ini");
    if (config_file.is_open()) {
        auto ltrim = [](std::string& s){ s.erase(s.begin(), std::find_if(s.begin(), s.end(), [](int ch){ return !std::isspace(ch); })); };
        auto rtrim = [](std::string& s){ s.erase(std::find_if(s.rbegin(), s.rend(), [](int ch){ return !std::isspace(ch); }).base(), s.end()); };
        auto trim = [&](std::string& s){ ltrim(s); rtrim(s); };
        std::string line;
        while (std::getline(config_file, line)) {
            std::string raw = line; trim(raw);
            if (raw.empty() || raw[0]=='#' || raw[0]==';' || (raw.front()=='[' && raw.back()==']')) continue;
            auto pos = raw.find('='); if (pos==std::string::npos) continue;
            std::string key = raw.substr(0,pos); trim(key);
            std::string val = raw.substr(pos+1); trim(val);
            if (key == "storage_path" || key == "data_path") {
                storage_path_ = val;
            } else if (key == "port") {
                try { port_ = std::stoi(val); } catch(...) {}
            } else if (key == "max_connections") {
                try { max_connections_ = std::stoi(val); } catch(...) {}
            }
        }
        config_file.close();
    }

    return true;
}

void App::setupSignalHandlers() {
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
}

int main(int argc, char* argv[]) {
    (void)argc; 
    (void)argv; 
    App app;
    
    if (!app.initialize()) {
        std::cerr << "Failed to initialize application" << std::endl;
        return 1;
    }
    
    app.run();
    
    return 0;
}


