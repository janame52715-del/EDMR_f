#ifndef _SEARCH_SERVICE_H_
#define _SEARCH_SERVICE_H_

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <mutex>
#include <vector>
#include <unordered_map>
#include <thread>
#include <atomic>
#include <cstdint>
#include <sgx_urts.h>
#include <string>

// 前向声明
class HttpServer;

class SearchService {
public:
    SearchService();
    ~SearchService();

    bool initialize(const std::string& config_path = "");
    void shutdown();
    
    // 陷门生成相关
    bool initializeTrapdoorGenerator(const std::vector<std::string>& dictionary,
                                   const std::vector<double>& idf_values);
    std::vector<double> generateTrapdoor(const std::vector<double>& query_vector);
    
    // 搜索相关
    std::vector<std::string> executeEncryptedSearch(const std::vector<double>& trapdoor, int top_k);
    
    // 统计信息
    std::map<std::string, std::string> getStatistics() const;
    
    // HTTP服务器相关
    void startHttpServer(int port);
    void stopHttpServer();

private:
    void updateStatistics(const std::string& key, const std::string& value);
    bool initializeEnclave();
    void destroyEnclave();
    bool loadConfig(const std::string& config_path);
    std::string proxyStoSearch(const std::string& raw_request);
    static size_t curlWriteCallback(char* ptr, size_t size, size_t nmemb, void* userdata);
    bool fetchStoDictIdf();
    bool parseStoDictIdfJson(const std::string& json,
                             int& dim,
                             std::vector<std::string>& dict,
                             std::vector<double>& idf,
                             std::vector<uint8_t>& array_s);

private:
    void processClientRequest(const std::string& request);
    std::string handleSearchRequest(const std::string& request);
    std::string handleStatisticsRequest();
    bool loadArraySFromFile(const std::string& path, int expected_dim, std::vector<uint8_t>& out);
    
    std::unique_ptr<HttpServer> m_http_server;
    std::map<std::string, std::string> m_statistics;
    mutable std::mutex m_mutex;
    std::atomic<bool> m_initialized;
    int m_port;
    sgx_enclave_id_t m_enclave_id;

    // STO endpoint
    std::string m_sto_host = "127.0.0.1";
    int m_sto_port = 8001;

    // DEC endpoint（从config.ini读取），用于自动解密
    std::string m_dec_host = "127.0.0.1";
    int m_dec_port = 8003;

    // VER endpoint（用于 DU 身份认证）
    std::string m_ver_host = "127.0.0.1";
    int m_ver_port = 8011;

    // Aligned dictionary/IDF for trapdoor generation
    int m_dim = 0;
    std::vector<std::string> m_dictionary;
    std::vector<double> m_idf;
    std::unordered_map<std::string,int> m_word_to_index;
    // S 向量（与索引构建一致的分裂掩码），来自 STO 下发
    std::vector<uint8_t> m_array_s;

    // 当前数据集ID（默认为空，表示默认数据集）
    std::string m_active_dataset_id;

    // 可选：从文件加载 S（当 STO 未下发 array_s 时使用）
    std::string m_s_file;
};

#endif


