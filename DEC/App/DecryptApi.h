#ifndef DECRYPT_API_H
#define DECRYPT_API_H

#include <string>
#include <map>
#include <vector>
#include "App.h"

class DecryptApi {
public:
    DecryptApi(DecryptionService* decryption_service);
    ~DecryptApi();
    
    // 处理解密请求
    std::string handleDecryptRequest(const std::string& request_body);
    
    // 处理批量解密请求
    std::string handleBatchDecryptRequest(const std::string& request_body);
    
    // 处理统计信息请求
    std::string handleStatisticsRequest();
    
    // 处理健康检查请求
    std::string handleHealthRequest();

private:
    DecryptionService* m_decryption_service;
    
    // 内部方法
    std::string parseJsonRequest(const std::string& json_str, std::map<std::string, std::string>& params);
    std::string createJsonResponse(bool success, const std::string& message, const std::string& data = "");
    std::string createJsonError(const std::string& error_message);
    std::string createJsonSuccess(const std::string& message, const std::string& data = "");
    
    // 解密相关
    std::string decryptSingleDocument(const std::string& doc_id, const std::string& encrypted_content);
    std::string decryptMultipleDocuments(const std::vector<std::string>& doc_ids, const std::vector<std::string>& encrypted_contents);
    
    // 简单的JSON解析（用于基本需求）
    std::string extractJsonValue(const std::string& json, const std::string& key);
    std::vector<std::string> extractJsonArray(const std::string& json, const std::string& key);
};

#endif // DECRYPT_API_H

