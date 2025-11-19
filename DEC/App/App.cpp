#include "App.h"
#include "HttpServer.h"
#include "DecryptApi.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <chrono>
#include <algorithm>
#include <cstring>
#include <csignal>
#include <openssl/sha.h>
#include <cstdint>
#include <fstream>
#include <vector>

// 全局变量
DecryptionService* g_decryption_service = nullptr;

// OCALL 实现（与EDL一致，需C链接）
extern "C" {
void ocall_print_string(const char* str) {
    if (str) {
        std::cout << "[OCALL] " << str << std::endl;
    }
}

uint64_t ocall_get_time() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

void ocall_log_error(const char* error) {
    if (error) {
        std::cerr << "[OCALL][ERROR] " << error << std::endl;
    }
}

void ocall_send_to_com(const char* plaintext) {
    // TODO: 集成COM服务。当前先打印以保证链接通过。
    if (plaintext) {
        std::cout << "[OCALL] send_to_com: " << plaintext << std::endl;
    }
}

void ocall_read_file(const char* path, char* buf, size_t buf_size, size_t* bytes_read) {
    if (!path || !buf || !bytes_read) {
        if (bytes_read) *bytes_read = 0;
        return;
    }
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) {
        *bytes_read = 0;
        return;
    }
    ifs.read(buf, static_cast<std::streamsize>(buf_size));
    *bytes_read = static_cast<size_t>(ifs.gcount());
    ifs.close();
}
}

// 信号处理
void signalHandler(int signal) {
    if (g_decryption_service) {
        std::cout << "Received signal " << signal << ", shutting down..." << std::endl;
        g_decryption_service->stop();
    }
}

DecryptionService::DecryptionService() 
    : m_enclave_id(0)
    , m_enclave_created(false)
    , m_running(false)
    , m_port(8003)
    , m_host("0.0.0.0")
    , m_max_connections(100)
{
    // 初始化统计信息
    m_statistics["total_decryptions"] = "0";
    m_statistics["successful_decryptions"] = "0";
    m_statistics["failed_decryptions"] = "0";
    m_statistics["average_decryption_time"] = "0";
    m_statistics["enclave_status"] = "not_created";
    m_statistics["active_keys"] = "0";
    m_statistics["http_server_status"] = "not_started";
}

DecryptionService::~DecryptionService() {
    stop();
    destroyEnclave();
}

bool DecryptionService::initialize(const std::string& config_path) {
    std::cout << "Initializing DEC Decryption Service..." << std::endl;
    
    m_config_path = config_path;
    
    // 加载配置
    if (!loadConfiguration()) {
        std::cerr << "Failed to load configuration" << std::endl;
        return false;
    }
    
    // 创建Enclave
    if (!createEnclave()) {
        std::cerr << "Failed to create enclave" << std::endl;
        return false;
    }

    // 初始化 Enclave 内部解密引擎（确保后续可设置固定密钥/映射）
    {
        sgx_status_t st = ecall_initialize_decryption_engine(m_enclave_id);
        if (st != SGX_SUCCESS) {
            std::cerr << "Failed to initialize decryption engine in enclave: " << std::hex << st << std::endl;
            return false;
        }
    }
    
    updateStatistics("enclave_status", "created");
    std::cout << "DEC Decryption Service initialized successfully" << std::endl;
    return true;
}

bool DecryptionService::start() {
    if (m_running) {
        std::cout << "Service is already running" << std::endl;
        return true;
    }
    
    std::cout << "Starting DEC Decryption Service on " << m_host << ":" << m_port << std::endl;
    
    // 初始化HTTP服务器
    m_http_server = std::make_unique<HttpServer>();
    m_decrypt_api = std::make_unique<DecryptApi>(this);
    
    // 设置请求处理器
    m_http_server->setDecryptHandler([this](const std::string& request) {
        return m_decrypt_api->handleDecryptRequest(request);
    });
    
    m_http_server->setBatchDecryptHandler([this](const std::string& request) {
        return m_decrypt_api->handleBatchDecryptRequest(request);
    });
    
    m_http_server->setStatisticsHandler([this]() {
        return m_decrypt_api->handleStatisticsRequest();
    });
    
    m_http_server->setHealthHandler([this]() {
        return m_decrypt_api->handleHealthRequest();
    });
    
    // 启动HTTP服务器
    if (!m_http_server->start(m_port, m_host)) {
        std::cerr << "Failed to start HTTP server" << std::endl;
        return false;
    }
    
    m_running = true;
    m_service_thread = std::thread(&DecryptionService::serviceLoop, this);
    
    updateStatistics("service_status", "running");
    updateStatistics("http_server_status", "started");
    std::cout << "DEC Decryption Service started successfully" << std::endl;
    return true;
}

void DecryptionService::stop() {
    if (!m_running) {
        return;
    }
    
    std::cout << "Stopping DEC Decryption Service..." << std::endl;
    
    m_running = false;
    m_cv.notify_all();
    
    // 停止HTTP服务器
    if (m_http_server) {
        m_http_server->stop();
        updateStatistics("http_server_status", "stopped");
    }
    
    if (m_service_thread.joinable()) {
        m_service_thread.join();
    }
    
    updateStatistics("service_status", "stopped");
    std::cout << "DEC Decryption Service stopped" << std::endl;
}

std::string DecryptionService::decryptDocument(const std::string& encrypted_doc_id,
                                              const std::string& encrypted_content) {
    auto start_time = std::chrono::high_resolution_clock::now();
    
    try {
        if (!m_enclave_created) {
            throw std::runtime_error("Enclave not created");
        }
        // 确保每次解密前映射已加载（启动时可能映射文件尚未生成）
        {
            const char* map_path = "/opt/EDMR_f/DEC/document_index.csv";
            (void)ecall_set_document_mapping_file(m_enclave_id, map_path);
        }
        
        // 调用Enclave解密文档
        std::string decrypted_content(4096, '\0'); // 预分配缓冲区
        sgx_status_t status = ecall_decrypt_document(m_enclave_id, 
                                                    encrypted_doc_id.c_str(),
                                                    encrypted_content.c_str(),
                                                    &decrypted_content[0], 
                                                    decrypted_content.length());
        
        if (status != SGX_SUCCESS) {
            throw std::runtime_error("Failed to decrypt document in enclave");
        }
        
        // 更新统计信息
        auto end_time = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time);
        
        updateStatistics("total_decryptions", std::to_string(std::stoi(m_statistics["total_decryptions"]) + 1));
        updateStatistics("successful_decryptions", std::to_string(std::stoi(m_statistics["successful_decryptions"]) + 1));
        
        // 更新平均解密时间
        int total_decryptions = std::stoi(m_statistics["total_decryptions"]);
        double current_avg = std::stod(m_statistics["average_decryption_time"]);
        double new_avg = (current_avg * (total_decryptions - 1) + duration.count()) / total_decryptions;
        updateStatistics("average_decryption_time", std::to_string(new_avg));
        
        // 去除未使用的尾部\0：ECALL 已写入并以\0结尾
        size_t real_len = 0;
        while (real_len < decrypted_content.size() && decrypted_content[real_len] != '\0') ++real_len;
        decrypted_content.resize(real_len);
        return decrypted_content;
        
    } catch (const std::exception& e) {
        std::cerr << "Document decryption failed: " << e.what() << std::endl;
        updateStatistics("failed_decryptions", std::to_string(std::stoi(m_statistics["failed_decryptions"]) + 1));
        return "";
    }
}

std::vector<std::string> DecryptionService::decryptDocuments(
    const std::vector<std::string>& encrypted_doc_ids,
    const std::vector<std::string>& encrypted_contents) {
    
    std::vector<std::string> decrypted_documents;
    
    if (encrypted_doc_ids.size() != encrypted_contents.size()) {
        std::cerr << "Document IDs and contents size mismatch" << std::endl;
        return decrypted_documents;
    }
    
    for (size_t i = 0; i < encrypted_doc_ids.size(); ++i) {
        std::string decrypted = decryptDocument(encrypted_doc_ids[i], encrypted_contents[i]);
        if (!decrypted.empty()) {
            decrypted_documents.push_back(decrypted);
        }
    }
    
    return decrypted_documents;
}

bool DecryptionService::addDecryptionKey(const std::string& key_id,
                                        const std::string& encrypted_key) {
    if (!m_enclave_created) {
        std::cerr << "Enclave not created" << std::endl;
        return false;
    }
    
    sgx_status_t status = ecall_add_decryption_key(m_enclave_id,
                                           key_id.c_str(),
                                           encrypted_key.c_str());
    
    if (status == SGX_SUCCESS) {
        updateStatistics("active_keys", std::to_string(std::stoi(m_statistics["active_keys"]) + 1));
        return true;
    }
    
    return false;
}

bool DecryptionService::setFixedAESKey(const std::string& key) {
    if (!m_enclave_created) {
        std::cerr << "Enclave not created" << std::endl;
        return false;
    }
    
    sgx_status_t status = ecall_set_fixed_aes_key(m_enclave_id, key.c_str());
    
    if (status == SGX_SUCCESS) {
        updateStatistics("fixed_aes_key_set", "true");
        return true;
    }
    
    return false;
}

bool DecryptionService::setDocumentMappingFile(const std::string& file_path) {
    if (!m_enclave_created) {
        std::cerr << "Enclave not created" << std::endl;
        return false;
    }
    
    sgx_status_t status = ecall_set_document_mapping_file(m_enclave_id, file_path.c_str());
    
    if (status == SGX_SUCCESS) {
        updateStatistics("mapping_file_set", file_path);
        return true;
    }
    
    return false;
}

bool DecryptionService::removeDecryptionKey(const std::string& key_id) {
    if (!m_enclave_created) {
        std::cerr << "Enclave not created" << std::endl;
        return false;
    }
    
    sgx_status_t status = ecall_remove_decryption_key(m_enclave_id,
                                              key_id.c_str());
    
    if (status == SGX_SUCCESS) {
        updateStatistics("active_keys", std::to_string(std::stoi(m_statistics["active_keys"]) - 1));
        return true;
    }
    
    return false;
}

bool DecryptionService::rotateDecryptionKey(const std::string& old_key_id,
                                           const std::string& new_key_id,
                                           const std::string& new_encrypted_key) {
    if (!m_enclave_created) {
        std::cerr << "Enclave not created" << std::endl;
        return false;
    }
    
    sgx_status_t status = ecall_rotate_decryption_key(m_enclave_id,
                                              old_key_id.c_str(),
                                              new_key_id.c_str(),
                                              new_encrypted_key.c_str());
    
    return (status == SGX_SUCCESS);
}

bool DecryptionService::isRunning() const {
    return m_running;
}

std::map<std::string, std::string> DecryptionService::getStatistics() const {
    std::lock_guard<std::mutex> lock(m_stats_mutex);
    return m_statistics;
}

bool DecryptionService::createEnclave() {
    sgx_launch_token_t token = {0};
    int updated = 0;
    
    sgx_status_t status = sgx_create_enclave("enclave.signed.so", SGX_DEBUG_FLAG, 
                                            &token, &updated, &m_enclave_id, nullptr);
    
    if (status != SGX_SUCCESS) {
        std::cerr << "Failed to create enclave: " << std::hex << status << std::endl;
        return false;
    }
    
    m_enclave_created = true;
    std::cout << "Enclave created successfully with ID: " << m_enclave_id << std::endl;
    return true;
}

void DecryptionService::destroyEnclave() {
    if (m_enclave_created) {
        sgx_destroy_enclave(m_enclave_id);
        m_enclave_created = false;
        std::cout << "Enclave destroyed" << std::endl;
    }
}

bool DecryptionService::loadConfiguration() {
    std::ifstream config_file(m_config_path);
    if (!config_file.is_open()) {
        std::cout << "Configuration file not found, using defaults" << std::endl;
        return true;
    }
    
    std::string line;
    while (std::getline(config_file, line)) {
        if (line.empty() || line[0] == '#') continue;
        
        size_t pos = line.find('=');
        if (pos != std::string::npos) {
            std::string key = line.substr(0, pos);
            std::string value = line.substr(pos + 1);
            
            // 去除空格
            key.erase(0, key.find_first_not_of(" \t"));
            key.erase(key.find_last_not_of(" \t") + 1);
            value.erase(0, value.find_first_not_of(" \t"));
            value.erase(value.find_last_not_of(" \t") + 1);
            
            if (key == "port") {
                m_port = std::stoi(value);
            } else if (key == "host") {
                m_host = value;
            } else if (key == "max_connections") {
                m_max_connections = std::stoi(value);
            }
        }
    }
    
    config_file.close();
    return true;
}

void DecryptionService::updateStatistics(const std::string& key, const std::string& value) {
    std::lock_guard<std::mutex> lock(m_stats_mutex);
    m_statistics[key] = value;
}

void DecryptionService::serviceLoop() {
    std::cout << "Service loop started" << std::endl;
    
    while (m_running) {
        // 这里可以实现网络服务逻辑
        // 目前只是保持服务运行
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    
    std::cout << "Service loop ended" << std::endl;
}

bool DecryptionService::processClientRequest(const std::string& request, std::string& response) {
    // 解析请求
    std::istringstream iss(request);
    std::string command;
    iss >> command;
    
    if (command == "decrypt") {
        // 解析文档ID和内容
        std::string doc_id, content;
        iss >> doc_id >> content;
        
        // 执行解密
        std::string decrypted = decryptDocument(doc_id, content);
        
        if (!decrypted.empty()) {
            response = "decrypted: " + decrypted;
            return true;
        } else {
            response = "error: decryption failed";
            return false;
        }
        
    } else if (command == "status") {
        response = "status: running";
        return true;
    } else if (command == "stats") {
        auto stats = getStatistics();
        response = "stats:";
        for (const auto& stat : stats) {
            response += " " + stat.first + "=" + stat.second;
        }
        return true;
    }
    
    response = "error: unknown command";
    return false;
}

// 主函数
int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    std::cout << "DEC Decryption Component Starting..." << std::endl;
    
    // 设置信号处理
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    
    // 创建解密服务
    g_decryption_service = new DecryptionService();
    
    // 初始化服务
    if (!g_decryption_service->initialize()) {
        std::cerr << "Failed to initialize decryption service" << std::endl;
        delete g_decryption_service;
        return 1;
    }
    
    // 从文件加载固定AES密钥：读取 news_key，派生 SHA-256(32B)，以 HEX(64) 形式传入 Enclave
    {
        const std::string key_path = "/opt/EDMR_f/DEC/keys/news_key";
        std::ifstream kifs(key_path, std::ios::binary);
        if (kifs.is_open()) {
            std::string key_raw;
            key_raw.assign((std::istreambuf_iterator<char>(kifs)), std::istreambuf_iterator<char>());
            kifs.close();
            // 去掉换行
            while (!key_raw.empty() && (key_raw.back() == '\n' || key_raw.back() == '\r')) key_raw.pop_back();
            // 计算 SHA-256 -> 32B，然后转 64 位 HEX 字符串
            unsigned char digest[32];
            SHA256_CTX ctx; SHA256_Init(&ctx); SHA256_Update(&ctx, key_raw.data(), key_raw.size()); SHA256_Final(digest, &ctx);
            static const char* hex = "0123456789abcdef"; std::string hexKey; hexKey.reserve(64);
            for (int i=0;i<32;++i){ hexKey.push_back(hex[digest[i]>>4]); hexKey.push_back(hex[digest[i]&0xF]); }
            if (!g_decryption_service->setFixedAESKey(hexKey)) {
                std::cerr << "Warning: Failed to set fixed AES key (hex)" << std::endl;
            }
        } else {
            std::cerr << "Warning: Cannot open key file: " << key_path << std::endl;
        }
    }
    
    // 设置文档映射文件路径
    std::string mapping_file = "/opt/EDMR_f/DEC/document_index.csv";
    if (!g_decryption_service->setDocumentMappingFile(mapping_file)) {
        std::cerr << "Warning: Failed to set document mapping file" << std::endl;
    }
    
    // 启动服务
    if (!g_decryption_service->start()) {
        std::cerr << "Failed to start decryption service" << std::endl;
        delete g_decryption_service;
        return 1;
    }
    
    std::cout << "DEC Decryption Service is running. Press Ctrl+C to stop." << std::endl;
    
    // 保持服务运行
    while (g_decryption_service->isRunning()) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    
    // 清理
    delete g_decryption_service;
    std::cout << "DEC Decryption Service stopped." << std::endl;
    
    return 0;
}

