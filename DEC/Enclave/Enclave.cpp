#include "Enclave.h"
#include "Enclave_t.h" // OCALL声明
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <random>
#include <cstring>
#include "tiny_aes.h"
// 在Enclave内避免直接使用std::chrono，统一通过OCALL获取时间

// 全局变量
std::unique_ptr<DocumentDecryptor> g_document_decryptor = nullptr;
std::unique_ptr<KeyManager> g_key_manager = nullptr;

// AESDecryptor实现
AESDecryptor::AESDecryptor() : m_key_set(false) {
}

AESDecryptor::~AESDecryptor() {
}

static bool hexToBytes(const std::string& hex, std::string& out) {
    if (hex.size() % 2 != 0) return false;
    out.clear(); out.reserve(hex.size()/2);
    auto val=[](char c)->int{ if(c>='0'&&c<='9')return c-'0'; if(c>='a'&&c<='f')return c-'a'+10; if(c>='A'&&c<='F')return c-'A'+10; return -1; };
    for (size_t i=0;i<hex.size();i+=2){ int hi=val(hex[i]); int lo=val(hex[i+1]); if(hi<0||lo<0) return false; out.push_back((char)((hi<<4)|lo)); }
    return true;
}

bool AESDecryptor::setKey(const std::string& key) {
    // 支持 32 字节原始 key，或 64 位十六进制字符串
    if (key.length() == 32) {
        m_key = key;
    } else if (key.length() == 64) {
        std::string raw;
        if (!hexToBytes(key, raw) || raw.size() != 32) return false;
        m_key = raw;
    } else {
        return false;
    }
    m_key_set = true;
    return true;
}

bool AESDecryptor::decrypt(const std::string& encrypted_data, std::string& decrypted_data) {
    if (!m_key_set) {
        return false;
    }
    
    try {
        // 将字符串转换为字节数组
        std::vector<uint8_t> encrypted(encrypted_data.begin(), encrypted_data.end());
        std::vector<uint8_t> key(m_key.begin(), m_key.end());
        
        // 提取IV（前16字节）
        if (encrypted.size() < 16) {
            return false;
        }
        
        std::vector<uint8_t> iv(encrypted.begin(), encrypted.begin() + 16);
        std::vector<uint8_t> ciphertext(encrypted.begin() + 16, encrypted.end());
        
        // 解密
        std::vector<uint8_t> decrypted_bytes;
        if (!aes256_cbc_decrypt(ciphertext, key, iv, decrypted_bytes)) {
            return false;
        }
        
        // 移除PKCS7填充
        if (!remove_pkcs7_padding(decrypted_bytes)) {
            return false;
        }
        
        // 转换为字符串
        decrypted_data = std::string(decrypted_bytes.begin(), decrypted_bytes.end());
        return true;
        
    } catch (const std::exception& e) {
        return false;
    }
}

bool AESDecryptor::decryptFromBase64(const std::string& base64_encrypted, std::string& decrypted_data) {
    std::vector<uint8_t> encrypted_bytes;
    if (!base64_decode(base64_encrypted, encrypted_bytes)) {
        return false;
    }
    
    std::string encrypted_str(encrypted_bytes.begin(), encrypted_bytes.end());
    return decrypt(encrypted_str, decrypted_data);
}

bool AESDecryptor::aes256_cbc_decrypt(const std::vector<uint8_t>& encrypted, 
                                     const std::vector<uint8_t>& key,
                                     const std::vector<uint8_t>& iv,
                                     std::vector<uint8_t>& decrypted) {
    try {
        if (key.size() != 32 || iv.size() != 16) return false;
        if (encrypted.empty() || (encrypted.size() % 16) != 0) return false;
        decrypted.assign(encrypted.begin(), encrypted.end());
        AES_ctx ctx; AES_init_ctx_iv(&ctx, key.data(), iv.data());
        AES_CBC_decrypt_buffer(&ctx, decrypted.data(), decrypted.size());
        return true;
        
    } catch (const std::exception& e) {
        return false;
    }
}

bool AESDecryptor::base64_decode(const std::string& input, std::vector<uint8_t>& output) {
    static const std::string chars = 
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    
    std::string clean_input;
    for (char c : input) {
        if (c != '=' && chars.find(c) != std::string::npos) {
            clean_input += c;
        }
    }
    
    if (clean_input.length() % 4 != 0) {
        return false;
    }
    
    size_t padding = 0;
    if (!input.empty()) {
        if (input[input.length() - 1] == '=') padding++;
        if (input.length() > 1 && input[input.length() - 2] == '=') padding++;
    }
    
    size_t output_len = (clean_input.length() / 4) * 3;
    if (padding) output_len -= padding;
    
    output.clear();
    output.reserve(output_len);
    
    for (size_t i = 0; i < clean_input.length(); i += 4) {
        int vals[4];
        for (int j = 0; j < 4; ++j) {
            char c = clean_input[i + j];
            if (c == '=') {
                vals[j] = 0;
            } else {
                size_t pos = chars.find(c);
                if (pos == std::string::npos) {
                    return false;
                }
                vals[j] = static_cast<int>(pos);
            }
        }
        
        uint8_t byte1 = static_cast<uint8_t>((vals[0] << 2) | ((vals[1] & 0x30) >> 4));
        output.push_back(byte1);
        
        if (clean_input[i + 2] != '=') {
            uint8_t byte2 = static_cast<uint8_t>(((vals[1] & 0x0F) << 4) | ((vals[2] & 0x3C) >> 2));
            output.push_back(byte2);
        }
        
        if (clean_input[i + 3] != '=') {
            uint8_t byte3 = static_cast<uint8_t>(((vals[2] & 0x03) << 6) | vals[3]);
            output.push_back(byte3);
        }
    }
    
    return true;
}

bool AESDecryptor::remove_pkcs7_padding(std::vector<uint8_t>& data) {
    if (data.empty()) {
        return false;
    }
    
    uint8_t padding_len = data.back();
    if (padding_len == 0 || padding_len > 16) {
        return false;
    }
    
    if (data.size() < padding_len) {
        return false;
    }
    
    // 验证填充
    for (size_t i = data.size() - padding_len; i < data.size(); ++i) {
        if (data[i] != padding_len) {
            return false;
        }
    }
    
    data.resize(data.size() - padding_len);
    return true;
}

// DocumentMapper实现
DocumentMapper::DocumentMapper() {
    m_statistics["total_mappings"] = "0";
    m_statistics["loaded_mappings"] = "0";
    m_statistics["file_loaded"] = "false";
}

DocumentMapper::~DocumentMapper() {
}

bool DocumentMapper::loadMappingFile(const std::string& file_path) {
    try {
        const size_t BUF_SIZE = 4 * 1024 * 1024; // 4MB
        std::string buffer(BUF_SIZE, '\0');
        size_t bytes_read = 0;
        ocall_read_file(file_path.c_str(), &buffer[0], buffer.size(), &bytes_read);
        if (bytes_read == 0) {
            return false;
        }
        buffer.resize(bytes_read);
        
        std::istringstream iss(buffer);
        std::string line;
        int line_count = 0;
        while (std::getline(iss, line)) {
            if (line.empty() || line[0] == '#') continue;
            std::vector<std::string> fields = parseCSVLine(line);
            if (fields.size() >= 2) {
                m_document_mapping[fields[0]] = fields[1];
                line_count++;
            }
        }
        m_statistics["total_mappings"] = std::to_string(m_document_mapping.size());
        m_statistics["loaded_mappings"] = std::to_string(line_count);
        m_statistics["file_loaded"] = "true";
        return true;
    } catch (const std::exception& e) {
        return false;
    }
}

std::string DocumentMapper::getRealDocumentPath(const std::string& index_doc_id) {
    auto it = m_document_mapping.find(index_doc_id);
    if (it != m_document_mapping.end()) {
        return it->second;
    }
    return "";
}

std::map<std::string, std::string> DocumentMapper::getStatistics() const {
    return m_statistics;
}

std::vector<std::string> DocumentMapper::parseCSVLine(const std::string& line) {
    std::vector<std::string> fields;
    std::string field;
    bool in_quotes = false;
    
    for (char c : line) {
        if (c == '"') {
            in_quotes = !in_quotes;
        } else if (c == ',' && !in_quotes) {
            fields.push_back(field);
            field.clear();
        } else {
            field += c;
        }
    }
    
    if (!field.empty()) {
        fields.push_back(field);
    }
    
    return fields;
}

// DocumentDecryptor实现
DocumentDecryptor::DocumentDecryptor() : m_use_fixed_key(false) {
    m_statistics["total_decryptions"] = "0";
    m_statistics["successful_decryptions"] = "0";
    m_statistics["failed_decryptions"] = "0";
    m_statistics["average_decryption_time"] = "0";
    m_statistics["active_keys_count"] = "0";
    m_statistics["initialization_status"] = "not_initialized";
    m_statistics["aes_decryptor_ready"] = "false";
    m_statistics["document_mapper_ready"] = "false";
}

DocumentDecryptor::~DocumentDecryptor() {
    // 清理资源
}

bool DocumentDecryptor::initialize() {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    try {
        // 初始化AES解密器
        m_aes_decryptor = std::make_unique<AESDecryptor>();
        updateStatistics("aes_decryptor_ready", "true");
        
        // 初始化文档映射器
        m_document_mapper = std::make_unique<DocumentMapper>();
        updateStatistics("document_mapper_ready", "true");
        
        // 初始化密钥管理器
        if (!g_key_manager) {
            g_key_manager = std::make_unique<KeyManager>();
            g_key_manager->initialize();
        }
        
        updateStatistics("initialization_status", "initialized");
        return true;
        
    } catch (const std::exception& e) {
        log_error(("DocumentDecryptor initialization failed: " + std::string(e.what())).c_str());
        return false;
    }
}

std::string DocumentDecryptor::decryptDocument(const std::string& encrypted_doc_id,
                                              const std::string& encrypted_content) {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    uint64_t start_time = get_time();
    
    try {
        // 1. 根据索引文档ID获取真实文档路径
        std::string real_doc_path;
        if (m_document_mapper) {
            real_doc_path = m_document_mapper->getRealDocumentPath(encrypted_doc_id);
        }
        
        // 2. 如果找到了真实文档路径，读取真实文档内容
        std::string real_document_content;
        if (!real_doc_path.empty()) {
            // 若为相对路径，则默认拼接到/opt/EDMR_f/STO/dec_data下
            if (!real_doc_path.empty() && real_doc_path[0] != '/') {
                real_doc_path = std::string("/opt/EDMR_f/STO/dec_data/") + real_doc_path;
            }
            real_document_content = readRealDocument(real_doc_path);
        }
        
        // 3. 如果真实文档内容为空，使用传入的加密内容
        std::string content_to_decrypt = real_document_content.empty() ? encrypted_content : real_document_content;
        
        // 4. 获取解密密钥
        std::string key;
        if (m_use_fixed_key && !m_fixed_aes_key.empty()) {
            key = m_fixed_aes_key;
        } else {
            key = findDecryptionKey(encrypted_doc_id);
            if (key.empty()) {
                throw std::runtime_error("No decryption key found for document: " + encrypted_doc_id);
            }
        }
        
        // 5. 设置AES密钥并解密
        if (!m_aes_decryptor || !m_aes_decryptor->setKey(key)) {
            throw std::runtime_error("Failed to set AES key");
        }
        
        std::string decrypted_content;
        if (!m_aes_decryptor->decrypt(content_to_decrypt, decrypted_content)) {
            throw std::runtime_error("Failed to decrypt document content with AES");
        }
        
        // 6. 发送到COM组件
        sendToCom(decrypted_content);
        
        // 7. 更新统计信息
        uint64_t end_time = get_time();
        uint64_t duration_us = (end_time > start_time) ? (end_time - start_time) * 1000ULL : 0ULL;
        int total_decryptions = std::stoi(m_statistics["total_decryptions"]) + 1;
        int successful_decryptions = std::stoi(m_statistics["successful_decryptions"]) + 1;
        double current_avg = std::stod(m_statistics["average_decryption_time"]);
        double new_avg = (current_avg * (total_decryptions - 1) + static_cast<double>(duration_us)) / total_decryptions;
        
        updateStatistics("total_decryptions", std::to_string(total_decryptions));
        updateStatistics("successful_decryptions", std::to_string(successful_decryptions));
        updateStatistics("average_decryption_time", std::to_string(new_avg));
        
        return decrypted_content;
        
    } catch (const std::exception& e) {
        log_error(("Document decryption failed: " + std::string(e.what())).c_str());
        
        int total_decryptions = std::stoi(m_statistics["total_decryptions"]) + 1;
        int failed_decryptions = std::stoi(m_statistics["failed_decryptions"]) + 1;
        
        updateStatistics("total_decryptions", std::to_string(total_decryptions));
        updateStatistics("failed_decryptions", std::to_string(failed_decryptions));
        
        return "";
    }
}

std::vector<std::string> DocumentDecryptor::decryptDocuments(
    const std::vector<std::string>& encrypted_doc_ids,
    const std::vector<std::string>& encrypted_contents) {
    
    std::vector<std::string> decrypted_documents;
    
    if (encrypted_doc_ids.size() != encrypted_contents.size()) {
        log_error("Document IDs and contents size mismatch");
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

bool DocumentDecryptor::addDecryptionKey(const std::string& key_id,
                                        const std::string& encrypted_key) {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    try {
        // 解密密钥
        std::string master_key = g_key_manager->getMasterKey();
        std::string decrypted_key = g_key_manager->decryptKey(encrypted_key, master_key);
        
        // 存储密钥
        m_decryption_keys[key_id] = decrypted_key;
        
        // 更新统计信息
        int active_keys = std::stoi(m_statistics["active_keys_count"]) + 1;
        updateStatistics("active_keys_count", std::to_string(active_keys));
        
        return true;
        
    } catch (const std::exception& e) {
        log_error(("Failed to add decryption key: " + std::string(e.what())).c_str());
        return false;
    }
}

bool DocumentDecryptor::removeDecryptionKey(const std::string& key_id) {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    try {
        auto it = m_decryption_keys.find(key_id);
        if (it != m_decryption_keys.end()) {
            m_decryption_keys.erase(it);
            
            // 更新统计信息
            int active_keys = std::stoi(m_statistics["active_keys_count"]) - 1;
            updateStatistics("active_keys_count", std::to_string(active_keys));
            
            return true;
        }
        
        return false;
        
    } catch (const std::exception& e) {
        log_error(("Failed to remove decryption key: " + std::string(e.what())).c_str());
        return false;
    }
}

bool DocumentDecryptor::rotateDecryptionKey(const std::string& old_key_id,
                                           const std::string& new_key_id,
                                           const std::string& new_encrypted_key) {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    try {
        // 移除旧密钥
        if (!removeDecryptionKey(old_key_id)) {
            return false;
        }
        
        // 添加新密钥
        if (!addDecryptionKey(new_key_id, new_encrypted_key)) {
            return false;
        }
        
        // 更新活动密钥ID
        m_active_key_id = new_key_id;
        
        return true;
        
    } catch (const std::exception& e) {
        log_error(("Failed to rotate decryption key: " + std::string(e.what())).c_str());
        return false;
    }
}

std::map<std::string, std::string> DocumentDecryptor::getStatistics() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_statistics;
}

std::string DocumentDecryptor::findDecryptionKey(const std::string& doc_id) {
    (void)doc_id;
    // 简单的密钥查找逻辑
    // 实际实现可能需要更复杂的密钥映射
    
    if (!m_active_key_id.empty()) {
        auto it = m_decryption_keys.find(m_active_key_id);
        if (it != m_decryption_keys.end()) {
            return it->second;
        }
    }
    
    // 如果没有活动密钥，尝试查找任何可用的密钥
    if (!m_decryption_keys.empty()) {
        return m_decryption_keys.begin()->second;
    }
    
    return "";
}

bool DocumentDecryptor::setFixedAESKey(const std::string& key) {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    // 接受 32 字节原始 key 或 64 位 HEX 编码
    std::string raw = key;
    if (key.length() == 64) {
        std::string decoded; if (!hexToBytes(key, decoded)) return false; raw = decoded;
    }
    if (raw.length() != 32) return false;
    m_fixed_aes_key = raw;
    m_use_fixed_key = true;
    
    updateStatistics("fixed_key_set", "true");
    return true;
}

bool DocumentDecryptor::setDocumentMappingFile(const std::string& file_path) {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    if (!m_document_mapper) {
        return false;
    }
    
    bool success = m_document_mapper->loadMappingFile(file_path);
    if (success) {
        updateStatistics("mapping_file_loaded", "true");
        updateStatistics("mapping_file_path", file_path);
    }
    
    return success;
}

std::string DocumentDecryptor::readRealDocument(const std::string& real_doc_path) {
    try {
        const size_t BUF_SIZE = 4 * 1024 * 1024; // 4MB
        std::string buffer(BUF_SIZE, '\0');
        size_t bytes_read = 0;
        ocall_read_file(real_doc_path.c_str(), &buffer[0], buffer.size(), &bytes_read);
        if (bytes_read == 0) {
            return "";
        }
        buffer.resize(bytes_read);
        return buffer;
    } catch (const std::exception& e) {
        log_error(("Failed to read real document: " + std::string(e.what())).c_str());
        return "";
    }
}

bool DocumentDecryptor::decryptWithKey(const std::string& encrypted_content,
                                      const std::string& key,
                                      std::string& decrypted_content) {
    try {
        // 使用AES解密器
        if (!m_aes_decryptor) {
            return false;
        }
        
        if (!m_aes_decryptor->setKey(key)) {
            return false;
        }
        
        return m_aes_decryptor->decrypt(encrypted_content, decrypted_content);
        
    } catch (const std::exception& e) {
        log_error(("Decryption with key failed: " + std::string(e.what())).c_str());
        return false;
    }
}

void DocumentDecryptor::updateStatistics(const std::string& key, const std::string& value) {
    m_statistics[key] = value;
}

void DocumentDecryptor::sendToCom(const std::string& plaintext) {
    // 发送明文文档到COM组件
    // 这里可以实现与COM组件的通信逻辑
    send_to_com(plaintext.c_str());
}

// KeyManager实现
KeyManager::KeyManager() {
    m_statistics["total_keys_generated"] = "0";
    m_statistics["total_keys_encrypted"] = "0";
    m_statistics["total_keys_decrypted"] = "0";
    m_statistics["initialization_status"] = "not_initialized";
}

KeyManager::~KeyManager() {
    // 清理资源
}

bool KeyManager::initialize() {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    try {
        // 生成主密钥
        m_master_key = generateRandomKey(32);
        
        updateStatistics("initialization_status", "initialized");
        return true;
        
    } catch (const std::exception& e) {
        log_error(("KeyManager initialization failed: " + std::string(e.what())).c_str());
        return false;
    }
}

std::string KeyManager::generateDecryptionKey() {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    try {
        std::string key = generateRandomKey(32);
        
        int total_keys = std::stoi(m_statistics["total_keys_generated"]) + 1;
        updateStatistics("total_keys_generated", std::to_string(total_keys));
        
        return key;
        
    } catch (const std::exception& e) {
        log_error(("Failed to generate decryption key: " + std::string(e.what())).c_str());
        return "";
    }
}

std::string KeyManager::encryptKey(const std::string& key, const std::string& master_key) {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    try {
        // 简化的密钥加密实现
        // 实际实现应该使用适当的加密算法
        
        std::string encrypted_key = key;
        for (size_t i = 0; i < encrypted_key.length(); ++i) {
            encrypted_key[i] ^= master_key[i % master_key.length()];
        }
        
        int total_encrypted = std::stoi(m_statistics["total_keys_encrypted"]) + 1;
        updateStatistics("total_keys_encrypted", std::to_string(total_encrypted));
        
        return encrypted_key;
        
    } catch (const std::exception& e) {
        log_error(("Failed to encrypt key: " + std::string(e.what())).c_str());
        return "";
    }
}

std::string KeyManager::decryptKey(const std::string& encrypted_key, const std::string& master_key) {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    try {
        // 简化的密钥解密实现
        // 实际实现应该使用适当的加密算法
        
        std::string decrypted_key = encrypted_key;
        for (size_t i = 0; i < decrypted_key.length(); ++i) {
            decrypted_key[i] ^= master_key[i % master_key.length()];
        }
        
        int total_decrypted = std::stoi(m_statistics["total_keys_decrypted"]) + 1;
        updateStatistics("total_keys_decrypted", std::to_string(total_decrypted));
        
        return decrypted_key;
        
    } catch (const std::exception& e) {
        log_error(("Failed to decrypt key: " + std::string(e.what())).c_str());
        return "";
    }
}

std::string KeyManager::getMasterKey() {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_master_key;
}

std::map<std::string, std::string> KeyManager::getStatistics() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_statistics;
}

void KeyManager::updateStatistics(const std::string& key, const std::string& value) {
    m_statistics[key] = value;
}

std::string KeyManager::generateRandomKey(size_t length) {
    std::string key(length, '\0');
    
    for (size_t i = 0; i < length; ++i) {
        uint8_t random_byte;
        sgx_read_rand(&random_byte, 1);
        key[i] = static_cast<char>(random_byte);
    }
    
    return key;
}

// 辅助函数实现
void print_string(const char* str) {
    (void)str;
    // 在Enclave中打印字符串（简化实现）
    // 实际实现可能需要通过OCall
}

uint64_t get_time() {
    uint64_t ms = 0;
    ocall_get_time(&ms);
    return ms;
}

void log_error(const char* error) {
    (void)error;
    // 在Enclave中记录错误（简化实现）
    // 实际实现可能需要通过OCall
}

void send_to_com(const char* plaintext) {
    (void)plaintext;
    // 发送明文文档到COM组件（简化实现）
    // 实际实现可能需要通过OCall
}

// EDL函数实现
extern "C" {
    void ecall_debug_ping() {
        // 调试用的无参函数
        if (g_document_decryptor) {
            g_document_decryptor->initialize();
        }
    }
    
    void ecall_initialize_decryption_engine() {
        if (!g_document_decryptor) {
            g_document_decryptor = std::make_unique<DocumentDecryptor>();
        }
        g_document_decryptor->initialize();
    }
    
    void ecall_set_fixed_aes_key(const char* key) {
        if (!g_document_decryptor) {
            return;
        }
        
        std::string key_str(key);
        g_document_decryptor->setFixedAESKey(key_str);
    }
    
    void ecall_set_document_mapping_file(const char* file_path) {
        if (!g_document_decryptor) {
            return;
        }
        
        std::string path_str(file_path);
        g_document_decryptor->setDocumentMappingFile(path_str);
    }
    
    void ecall_decrypt_document(const char* encrypted_doc_id,
                               const char* encrypted_content,
                               char* decrypted_content,
                               size_t result_len) {
        if (!g_document_decryptor) {
            return;
        }
        
        std::string doc_id(encrypted_doc_id);
        std::string content(encrypted_content);
        
        std::string result = g_document_decryptor->decryptDocument(doc_id, content);
        
        if (result_len > 0) {
            size_t n = (result.length() < (result_len - 1)) ? result.length() : (result_len - 1);
            if (result_len >= 1) {
                if (n > 0) memcpy(decrypted_content, result.c_str(), n);
                decrypted_content[n] = '\0';
            }
        }
    }
    
    // 批量接口已移除以避免edger8r的flexible array限制
    
    void ecall_add_decryption_key(const char* key_id, const char* encrypted_key) {
        if (!g_document_decryptor) {
            return;
        }
        
        std::string key_id_str(key_id);
        std::string encrypted_key_str(encrypted_key);
        
        g_document_decryptor->addDecryptionKey(key_id_str, encrypted_key_str);
    }
    
    void ecall_remove_decryption_key(const char* key_id) {
        if (!g_document_decryptor) {
            return;
        }
        
        std::string key_id_str(key_id);
        g_document_decryptor->removeDecryptionKey(key_id_str);
    }
    
    void ecall_rotate_decryption_key(const char* old_key_id, const char* new_key_id, const char* new_encrypted_key) {
        if (!g_document_decryptor) {
            return;
        }
        
        std::string old_key_id_str(old_key_id);
        std::string new_key_id_str(new_key_id);
        std::string new_encrypted_key_str(new_encrypted_key);
        
        g_document_decryptor->rotateDecryptionKey(old_key_id_str, new_key_id_str, new_encrypted_key_str);
    }
    
    void rotate_decryption_key(const char* old_key_id, size_t old_key_id_len,
                              const char* new_key_id, size_t new_key_id_len,
                              const char* new_encrypted_key, size_t new_key_len) {
        if (!g_document_decryptor) {
            return;
        }
        
        std::string old_key_id_str(old_key_id, old_key_id_len);
        std::string new_key_id_str(new_key_id, new_key_id_len);
        std::string new_encrypted_key_str(new_encrypted_key, new_key_len);
        
        g_document_decryptor->rotateDecryptionKey(old_key_id_str, new_key_id_str, new_encrypted_key_str);
    }
    
    void ecall_get_decryption_statistics(char* statistics, size_t stats_size) {
        std::ostringstream oss;
        
        if (g_document_decryptor) {
            auto decryptor_stats = g_document_decryptor->getStatistics();
            
            oss << "{";
            bool first = true;
            for (const auto& stat : decryptor_stats) {
                if (!first) oss << ",";
                oss << "\"" << stat.first << "\":\"" << stat.second << "\"";
                first = false;
            }
            oss << "}";
        } else {
            oss << "{\"error\":\"Decryptor not initialized\"}";
        }
        
        std::string stats_str = oss.str();
        if (stats_size > 0) {
            size_t n = (stats_str.length() < (stats_size - 1)) ? stats_str.length() : (stats_size - 1);
            if (stats_size >= 1) {
                if (n > 0) memcpy(statistics, stats_str.c_str(), n);
                statistics[n] = '\0';
            }
        }
    }
}

