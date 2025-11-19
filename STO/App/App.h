#ifndef APP_H
#define APP_H

#include <string>
#include <vector>
#include <map>
#include <memory>

class StorageService;
class StorageApi;

class App {
public:
    App();
    ~App();

    bool initialize();
    
    void run();
    
    void shutdown();

private:
    std::unique_ptr<StorageService> storage_service_;
    std::unique_ptr<StorageApi> storage_api_;
    bool is_running_;
    
    std::string storage_path_;
    int port_;
    int max_connections_;
    
    bool loadConfig();
    
    void setupSignalHandlers();
};

#endif // APP_H
