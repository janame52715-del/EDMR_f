#ifndef STORAGEAPI_H
#define STORAGEAPI_H

#include "HttpServer.h"
#include "StorageService.h"
#include <memory>

class StorageApi {
public:
    StorageApi();
    ~StorageApi();
    
    bool initialize(int port = 8001);
    
    bool start();
    
    void stop();
    
    bool isRunning() const;

private:
    std::unique_ptr<HttpServer> m_http_server;
    std::unique_ptr<StorageService> m_storage_service;
    int m_port = 8001;
    std::string m_host = "0.0.0.0";
    std::string m_storage_path = "/tmp/sto_data";
    std::string m_dataset_path = "";
    
    std::string handleHealth(const std::map<std::string, std::string>& params);
    std::string handleStoreDocument(const std::map<std::string, std::string>& params);
    std::string handleRetrieveDocument(const std::map<std::string, std::string>& params);
    std::string handleBuildIndex(const std::map<std::string, std::string>& params);
    std::string handleBuildIndexFromUploads(const std::map<std::string, std::string>& params);
    std::string handleSearch(const std::map<std::string, std::string>& params);
    std::string handleSearchEncrypted(const std::map<std::string, std::string>& params);
    std::string handleStatistics(const std::map<std::string, std::string>& params);
    std::string handleDictIDF(const std::map<std::string, std::string>& params);
    std::string handleEncParams(const std::map<std::string, std::string>& params);
    std::string handleUploadDictIDF(const std::map<std::string, std::string>& params);
    std::string handleUploadEncryptedDoc(const std::map<std::string, std::string>& params);
    std::string handleUploadIndexFile(const std::map<std::string, std::string>& params);
    std::string handleUploadIndexZip(const std::map<std::string, std::string>& params);
    std::string handleUploadMappingCsv(const std::map<std::string, std::string>& params);
    std::string handleUploadDatasetZip(const std::map<std::string, std::string>& params);
    std::string handleMapDocIds(const std::map<std::string, std::string>& params);
    std::string handleSetEncryptMs(const std::map<std::string, std::string>& params);
    std::string handleStorageUsage(const std::map<std::string, std::string>& params);
    std::string handleDatasets(const std::map<std::string, std::string>& params);
    
    std::string createJsonResponse(bool success, const std::string& message, const std::string& data = "");
    std::string parseJsonRequest(const std::string& json_str);

    void loadConfig();
    std::vector<std::string> split(const std::string& s, char delim);
    std::vector<std::string> parseKeywords(const std::string& raw) const;
    std::string normalizeDocPath(const std::string& raw_path) const;

    std::string m_dec_key_path = "/opt/EDMR_f/DEC/keys/news_key";
    std::string m_dec_data_dir = "/opt/EDMR_f/STO/dec_data"; 
    std::string m_dec_mapping_csv = "/opt/EDMR_f/DEC/document_index.csv";
    long long m_last_encrypt_ms = 0;
    long long m_recent_upload_acc_ms = 0;
    long long m_last_upload_tick_ms = 0; 
    std::string m_ver_host = "127.0.0.1";
    int m_ver_port = 8011;
    long long m_last_auth_do_us = 0; 

    bool ensureDir(const std::string& path);
    bool writeFile(const std::string& path, const std::vector<uint8_t>& data);
    bool readFile(const std::string& path, std::vector<uint8_t>& data);
    bool httpGetSimple(const std::string& host, int port, const std::string& path, std::string& resp);
    bool callVerVerifyDo(const std::string& do_id, long long& verify_us, bool& ok);
    bool sha256(const std::vector<uint8_t>& in, std::vector<uint8_t>& out32);
    bool aes256CbcEncrypt(const std::vector<uint8_t>& key32,
                          const std::vector<uint8_t>& plaintext,
                          std::vector<uint8_t>& out_iv_plus_ct);
    bool extractZip(const std::string& zip_path, const std::string& dst_dir);
    std::string relativePath(const std::string& root, const std::string& full);
};

#endif // STORAGEAPI_H




