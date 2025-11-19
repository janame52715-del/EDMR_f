#ifndef APP_H
#define APP_H

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <thread>
#include <atomic>
#include <mutex>
#include <condition_variable>

// SGX includes
#include "sgx_urts.h"
#include "Enclave_u.h"

class DecryptionService {
public:
    DecryptionService();
    ~DecryptionService();
    
    // 初始化解密服务
    bool initialize(const std::string& config_path = "config.ini");
    
    // 启动解密服务
    bool start();
    
    // 停止解密服务
    void stop();
    
    // 解密文档
    std::string decryptDocument(const std::string& encrypted_doc_id,
                               const std::string& encrypted_content);
    
    // 批量解密文档
    std::vector<std::string> decryptDocuments(
        const std::vector<std::string>& encrypted_doc_ids,
        const std::vector<std::string>& encrypted_contents
    );
    
    // 添加解密密钥
    bool addDecryptionKey(const std::string& key_id,
                         const std::string& encrypted_key);
    
    // 移除解密密钥
    bool removeDecryptionKey(const std::string& key_id);
    
    // 轮换解密密钥
    bool rotateDecryptionKey(const std::string& old_key_id,
                            const std::string& new_key_id,
                            const std::string& new_encrypted_key);
    
    // 设置固定AES密钥（用于简单模式）
    bool setFixedAESKey(const std::string& key);
    
    // 设置文档映射文件路径
    bool setDocumentMappingFile(const std::string& file_path);
    
    // 获取服务状态
    bool isRunning() const;
    
    // 获取统计信息
    std::map<std::string, std::string> getStatistics() const;

private:
    // SGX相关
    sgx_enclave_id_t m_enclave_id;
    bool m_enclave_created;
    
    // HTTP服务器
    std::unique_ptr<class HttpServer> m_http_server;
    std::unique_ptr<class DecryptApi> m_decrypt_api;
    
    // 服务状态
    std::atomic<bool> m_running;
    std::thread m_service_thread;
    std::mutex m_mutex;
    std::condition_variable m_cv;
    
    // 配置
    std::string m_config_path;
    int m_port;
    std::string m_host;
    int m_max_connections;
    
    // 统计信息
    mutable std::mutex m_stats_mutex;
    std::map<std::string, std::string> m_statistics;
    
    // 私有方法
    bool createEnclave();
    void destroyEnclave();
    bool loadConfiguration();
    void updateStatistics(const std::string& key, const std::string& value);
    void serviceLoop();
    bool processClientRequest(const std::string& request, std::string& response);
};

#endif // APP_H

