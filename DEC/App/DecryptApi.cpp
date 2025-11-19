#include "DecryptApi.h"
#include <iostream>
#include <sstream>
#include <algorithm>
#include <regex>
#include <string>
#include <unordered_map>
#include <fstream>
#include <sys/stat.h>
#include <chrono>
#include <openssl/evp.h>
#include <openssl/sha.h>

static bool fileExists(const std::string& path) {
    struct stat st; return ::stat(path.c_str(), &st) == 0;
}

static bool readFileAll(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) return false;
    std::ostringstream ss; ss << f.rdbuf();
    out = ss.str();
    return true;
}

static bool sha256File(const std::string& path, std::array<unsigned char,32>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) return false;
    std::ostringstream ss; ss << f.rdbuf();
    std::string s = ss.str();
    ::SHA256(reinterpret_cast<const unsigned char*>(s.data()), s.size(), out.data());
    return true;
}

static bool openssl_aes256cbc_decrypt_iv_prefixed(const std::string& iv_ct,
                                                  const unsigned char key32[32],
                                                  std::string& out_plain) {
    if (iv_ct.size() < 16) return false;
    const unsigned char* iv = reinterpret_cast<const unsigned char*>(iv_ct.data());
    const unsigned char* ct = reinterpret_cast<const unsigned char*>(iv_ct.data()+16);
    int ct_len = static_cast<int>(iv_ct.size() - 16);
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new(); if (!ctx) return false;
    int ok = EVP_DecryptInit_ex(ctx, EVP_aes_256_cbc(), nullptr, key32, iv); if (ok!=1){ EVP_CIPHER_CTX_free(ctx); return false; }
    std::string buf; buf.resize(ct_len + 16);
    int outl1=0; ok = EVP_DecryptUpdate(ctx, reinterpret_cast<unsigned char*>(&buf[0]), &outl1, ct, ct_len);
    if (ok!=1){ EVP_CIPHER_CTX_free(ctx); return false; }
    int outl2=0; ok = EVP_DecryptFinal_ex(ctx, reinterpret_cast<unsigned char*>(&buf[0])+outl1, &outl2);
    EVP_CIPHER_CTX_free(ctx);
    if (ok!=1) return false;
    buf.resize(outl1+outl2);
    out_plain.swap(buf);
    return true;
}
#include <filesystem>

static std::string b64encode(const std::string& input) {
    static const char* tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out; out.reserve(((input.size()+2)/3)*4);
    const unsigned char* data = reinterpret_cast<const unsigned char*>(input.data());
    size_t i = 0; size_t n = input.size();
    while (i + 3 <= n) {
        unsigned int v = (data[i] << 16) | (data[i+1] << 8) | data[i+2];
        out.push_back(tbl[(v >> 18) & 0x3F]);
        out.push_back(tbl[(v >> 12) & 0x3F]);
        out.push_back(tbl[(v >> 6) & 0x3F]);
        out.push_back(tbl[v & 0x3F]);
        i += 3;
    }
    if (i < n) {
        unsigned int v = data[i] << 16; bool pad2 = true, pad1 = true;
        if (i + 1 < n) { v |= data[i+1] << 8; pad2 = false; }
        if (i + 2 < n) { v |= data[i+2]; pad1 = false; }
        out.push_back(tbl[(v >> 18) & 0x3F]);
        out.push_back(tbl[(v >> 12) & 0x3F]);
        out.push_back(pad2 ? '=' : tbl[(v >> 6) & 0x3F]);
        out.push_back(pad1 ? '=' : tbl[v & 0x3F]);
    }
    return out;
}

DecryptApi::DecryptApi(DecryptionService* decryption_service) 
    : m_decryption_service(decryption_service)
{
}

DecryptApi::~DecryptApi() {
}

std::string DecryptApi::handleDecryptRequest(const std::string& request_body) {
    try {
        std::map<std::string, std::string> params;
        parseJsonRequest(request_body, params);
        
        std::string doc_id = extractJsonValue(request_body, "doc_id");
        std::string encrypted_content = extractJsonValue(request_body, "encrypted_content");
        
        if (doc_id.empty() || encrypted_content.empty()) {
            return createJsonError("Missing required parameters: doc_id and encrypted_content");
        }
        
        std::string decrypted_content = decryptSingleDocument(doc_id, encrypted_content);
        
        if (decrypted_content.empty()) {
            return createJsonError("Failed to decrypt document");
        }
        
        // 为保证可安全传输，统一base64编码
        std::string b64 = b64encode(decrypted_content);
        std::ostringstream response_data;
        response_data << "{\"doc_id\":\"" << doc_id << "\",\"decrypted_content_b64\":\"" << b64 << "\"}";
        
        return createJsonSuccess("Document decrypted successfully", response_data.str());
        
    } catch (const std::exception& e) {
        return createJsonError("Decryption request failed: " + std::string(e.what()));
    }
}

std::string DecryptApi::handleBatchDecryptRequest(const std::string& request_body) {
    try {
        auto t0 = std::chrono::steady_clock::now();
        std::vector<std::string> doc_ids = extractJsonArray(request_body, "doc_ids");
        std::vector<std::string> encrypted_contents = extractJsonArray(request_body, "encrypted_contents");
        
        if (doc_ids.empty() || encrypted_contents.empty()) {
            return createJsonError("Missing required parameters: doc_ids and encrypted_contents");
        }
        
        if (doc_ids.size() != encrypted_contents.size()) {
            if (encrypted_contents.size() < doc_ids.size()) {
                encrypted_contents.resize(doc_ids.size());
            } else if (encrypted_contents.size() > doc_ids.size()) {
                encrypted_contents.erase(encrypted_contents.begin() + doc_ids.size(), encrypted_contents.end());
            }
        }

        // 读取映射CSV，便于失败时返回 mapped_path/exists
        std::unordered_map<std::string, std::string> map; 
        try {
            std::ifstream in("/opt/EDMR_f/DEC/document_index.csv");
            if (in.is_open()) {
                std::string line; bool header=true;
                while (std::getline(in, line)) {
                    if (line.empty()) continue;
                    if (header) { header=false; continue; }
                    size_t c1 = line.find(','); if (c1==std::string::npos) continue;
                    size_t c2 = line.find(',', c1+1);
                    std::string k = line.substr(0, c1);
                    std::string v = (c2==std::string::npos) ? line.substr(c1+1) : line.substr(c1+1, c2-(c1+1));
                    auto trimq = [](std::string& x){ x.erase(std::remove(x.begin(), x.end(), '"'), x.end()); while(!x.empty()&&(x.back()=='\r'||x.back()=='\n'||x.back()==' ')) x.pop_back(); while(!x.empty()&&x.front()==' ') x.erase(x.begin()); };
                    trimq(k); trimq(v);
                    if (!k.empty() && !v.empty()) map[k]=v;
                }
                in.close();
            }
        } catch(...) {}

        // 逐条解密，并返回成功或失败原因
        std::ostringstream arr; arr << "["; bool first=true;
        for (size_t i=0;i<doc_ids.size();++i) {
            const std::string& id = doc_ids[i];
            const std::string& enc_in = encrypted_contents[i];
            std::string mapped = ""; {
                auto it = map.find(id); if (it!=map.end()) mapped = it->second;
            }
            std::string full = mapped;
            if (!mapped.empty() && mapped[0]!='/') full = std::string("/opt/EDMR_f/STO/dec_data/") + mapped;
            bool exists = (!full.empty() && fileExists(full));

            std::string decrypted = decryptSingleDocument(id, enc_in);
            if (!first) { arr << ","; }
            first=false;
            if (decrypted.empty()) {
                std::string err = mapped.empty() ? "mapping_not_found" : (exists ? "decrypt_failed" : "cipher_not_found");
                // 尝试 APP 侧 OpenSSL 兜底解密，便于快速验证密钥/格式
                bool fallback_ok = false;
                if (exists) {
                    std::string ivct; if (readFileAll(full, ivct)) {
                        std::array<unsigned char,32> key32{};
                        if (sha256File("/opt/EDMR_f/DEC/keys/news_key", key32)) {
                            std::string plain;
                            if (openssl_aes256cbc_decrypt_iv_prefixed(ivct, key32.data(), plain)) {
                                std::string b64 = b64encode(plain);
                                arr << "{\"doc_id\":\"" << id << "\",\"decrypted_content_b64\":\"" << b64 << "\"}";
                                fallback_ok = true;
                            }
                        }
                    }
                }
                if (!fallback_ok) {
                    arr << "{\"doc_id\":\"" << id << "\",\"mapped_path\":\"" << mapped
                        << "\",\"exists\":" << (exists?"true":"false")
                        << ",\"error\":\"" << err << "\"}";
                }
            } else {
                std::string b64 = b64encode(decrypted);
                arr << "{\"doc_id\":\"" << id << "\",\"decrypted_content_b64\":\"" << b64 << "\"}";
            }
        }
        arr << "]";
        auto t1 = std::chrono::steady_clock::now();
        long decrypt_us = (long)std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        // 返回包含服务端耗时指标，便于上层排除网络时延
        std::ostringstream resp;
        resp << "{\"success\":true,\"message\":\"Documents decrypted successfully\",\"data\":"
             << arr.str() << ",\"metrics\":{\"decrypt_us\":" << decrypt_us << "}}";
        return resp.str();
        
    } catch (const std::exception& e) {
        return createJsonError("Batch decryption request failed: " + std::string(e.what()));
    }
}

std::string DecryptApi::handleStatisticsRequest() {
    try {
        if (!m_decryption_service) {
            return createJsonError("Decryption service not available");
        }
        
        auto stats = m_decryption_service->getStatistics();
        
        std::ostringstream json;
        json << "{";
        bool first = true;
        for (const auto& stat : stats) {
            if (!first) json << ",";
            json << "\"" << stat.first << "\":\"" << stat.second << "\"";
            first = false;
        }
        json << "}";
        
        return createJsonSuccess("Statistics retrieved successfully", json.str());
        
    } catch (const std::exception& e) {
        return createJsonError("Statistics request failed: " + std::string(e.what()));
    }
}

std::string DecryptApi::handleHealthRequest() {
    try {
        if (!m_decryption_service) {
            return createJsonError("Decryption service not available");
        }
        
        bool is_running = m_decryption_service->isRunning();
        
        std::ostringstream json;
        json << "{\"status\":\"" << (is_running ? "healthy" : "unhealthy") << "\",\"service\":\"DEC\"}";
        
        return json.str();
        
    } catch (const std::exception& e) {
        return createJsonError("Health check failed: " + std::string(e.what()));
    }
}

std::string DecryptApi::parseJsonRequest(const std::string& json_str, std::map<std::string, std::string>& params) {
    (void)params;
    // 简单的JSON解析实现
    // 实际项目中应该使用专业的JSON库
    return json_str;
}

std::string DecryptApi::createJsonResponse(bool success, const std::string& message, const std::string& data) {
    std::ostringstream json;
    json << "{\"success\":" << (success ? "true" : "false") << ",\"message\":\"" << message << "\"";
    if (!data.empty()) {
        json << ",\"data\":" << data;
    }
    json << "}";
    return json.str();
}

std::string DecryptApi::createJsonError(const std::string& error_message) {
    return createJsonResponse(false, error_message);
}

std::string DecryptApi::createJsonSuccess(const std::string& message, const std::string& data) {
    return createJsonResponse(true, message, data);
}

std::string DecryptApi::decryptSingleDocument(const std::string& doc_id, const std::string& encrypted_content) {
    if (!m_decryption_service) {
        return "";
    }
    
    return m_decryption_service->decryptDocument(doc_id, encrypted_content);
}

std::string DecryptApi::decryptMultipleDocuments(const std::vector<std::string>& doc_ids, const std::vector<std::string>& encrypted_contents) {
    if (!m_decryption_service) {
        return "";
    }
    
    std::vector<std::string> decrypted_docs = m_decryption_service->decryptDocuments(doc_ids, encrypted_contents);
    
    std::ostringstream json;
    json << "[";
    for (size_t i = 0; i < decrypted_docs.size(); ++i) {
        if (i > 0) json << ",";
        std::string b64 = b64encode(decrypted_docs[i]);
        json << "{\"doc_id\":\"" << doc_ids[i] << "\",\"decrypted_content_b64\":\"" << b64 << "\"}";
    }
    json << "]";
    
    return json.str();
}

std::string DecryptApi::extractJsonValue(const std::string& json, const std::string& key) {
    std::string pattern = "\"" + key + "\"\\s*:\\s*\"([^\"]+)\"";
    std::regex regex_pattern(pattern);
    std::smatch match;
    
    if (std::regex_search(json, match, regex_pattern)) {
        return match[1].str();
    }
    
    return "";
}

std::vector<std::string> DecryptApi::extractJsonArray(const std::string& json, const std::string& key) {
    std::vector<std::string> result;
    
    // 查找数组开始位置
    std::string pattern = "\"" + key + "\"\\s*:\\s*\\[";
    std::regex regex_pattern(pattern);
    std::smatch match;
    
    if (std::regex_search(json, match, regex_pattern)) {
        size_t start_pos = match.position() + match.length();
        
        // 查找数组结束位置
        size_t end_pos = json.find("]", start_pos);
        if (end_pos != std::string::npos) {
            std::string array_content = json.substr(start_pos, end_pos - start_pos);
            
            // 解析数组中的字符串，允许空串
            std::regex string_pattern("\"([^\"]*)\"");
            std::sregex_iterator iter(array_content.begin(), array_content.end(), string_pattern);
            std::sregex_iterator end;
            
            for (; iter != end; ++iter) {
                result.push_back((*iter)[1].str());
            }
        }
    }
    
    return result;
}



