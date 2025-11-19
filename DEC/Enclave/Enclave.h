#ifndef ENCLAVE_H
#define ENCLAVE_H

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <mutex>
#include <chrono>
#include <unordered_map>
#include <cstring>

// SGX includes
#include "sgx_tseal.h"
#include "sgx_tcrypto.h"
#include "sgx_trts.h"
#include "sgx_utils.h"

// AES解密器类
class AESDecryptor {
public:
    AESDecryptor();
    ~AESDecryptor();
    
    // 设置AES密钥
    bool setKey(const std::string& key);
    
    // AES-256-CBC解密
    bool decrypt(const std::string& encrypted_data, std::string& decrypted_data);
    
    // 从Base64解码并解密
    bool decryptFromBase64(const std::string& base64_encrypted, std::string& decrypted_data);
    
private:
    std::string m_key;
    bool m_key_set;
    
    // 内部解密方法
    bool aes256_cbc_decrypt(const std::vector<uint8_t>& encrypted, 
                           const std::vector<uint8_t>& key,
                           const std::vector<uint8_t>& iv,
                           std::vector<uint8_t>& decrypted);
    
    // Base64解码
    bool base64_decode(const std::string& input, std::vector<uint8_t>& output);
    
    // PKCS7填充移除
    bool remove_pkcs7_padding(std::vector<uint8_t>& data);
};

// 文档映射管理器类
class DocumentMapper {
public:
    DocumentMapper();
    ~DocumentMapper();
    
    // 加载document_index.csv映射文件
    bool loadMappingFile(const std::string& file_path);
    
    // 根据索引文档ID获取真实文档路径
    std::string getRealDocumentPath(const std::string& index_doc_id);
    
    // 获取映射统计信息
    std::map<std::string, std::string> getStatistics() const;
    
private:
    std::map<std::string, std::string> m_document_mapping;
    std::map<std::string, std::string> m_statistics;
    
    // 解析CSV行
    std::vector<std::string> parseCSVLine(const std::string& line);
};

// 文档解密器类
class DocumentDecryptor {
public:
    DocumentDecryptor();
    ~DocumentDecryptor();
    
    // 初始化解密器
    bool initialize();
    
    // 解密单个文档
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
    
    // 获取统计信息
    std::map<std::string, std::string> getStatistics() const;

private:
    // 密钥管理
    std::unordered_map<std::string, std::string> m_decryption_keys;
    std::string m_active_key_id;
    
    // AES解密器
    std::unique_ptr<AESDecryptor> m_aes_decryptor;
    
    // 文档映射器
    std::unique_ptr<DocumentMapper> m_document_mapper;
    
    // 固定AES密钥（简单模式）
    std::string m_fixed_aes_key;
    bool m_use_fixed_key;
    
    // 统计信息
    mutable std::mutex m_mutex;
    std::map<std::string, std::string> m_statistics;
    
    // 内部方法
    std::string findDecryptionKey(const std::string& doc_id);
    bool decryptWithKey(const std::string& encrypted_content,
                       const std::string& key,
                       std::string& decrypted_content);
    void updateStatistics(const std::string& key, const std::string& value);
    void sendToCom(const std::string& plaintext);
    
    // 从文件读取真实文档内容
    std::string readRealDocument(const std::string& real_doc_path);
};

// 密钥管理器类
class KeyManager {
public:
    KeyManager();
    ~KeyManager();
    
    // 初始化密钥管理器
    bool initialize();
    
    // 生成新的解密密钥
    std::string generateDecryptionKey();
    
    // 加密密钥
    std::string encryptKey(const std::string& key, const std::string& master_key);
    
    // 解密密钥
    std::string decryptKey(const std::string& encrypted_key, const std::string& master_key);
    
    // 获取主密钥
    std::string getMasterKey();
    
    // 获取统计信息
    std::map<std::string, std::string> getStatistics() const;

private:
    std::string m_master_key;
    mutable std::mutex m_mutex;
    std::map<std::string, std::string> m_statistics;
    
    void updateStatistics(const std::string& key, const std::string& value);
    std::string generateRandomKey(size_t length);
};

// 全局变量
extern std::unique_ptr<DocumentDecryptor> g_document_decryptor;
extern std::unique_ptr<KeyManager> g_key_manager;

// 辅助函数
void print_string(const char* str);
uint64_t get_time();
void log_error(const char* error);
void send_to_com(const char* plaintext);

#endif // ENCLAVE_H

