#ifndef ENCRYPTION_HANDLER_H
#define ENCRYPTION_HANDLER_H

#include <string>
#include <vector>
#include <map>
#include <memory>

class EncryptionHandler {
public:
    EncryptionHandler();
    ~EncryptionHandler();

    bool initialize(const std::string& key_path = "");
    
    std::string encryptDocument(const std::string& plaintext, const std::string& doc_id);
    std::string decryptDocument(const std::string& encrypted_data, const std::string& doc_id);
    
    std::vector<std::string> encryptDocuments(const std::vector<std::string>& plaintexts, 
                                             const std::vector<std::string>& doc_ids);
    std::vector<std::string> decryptDocuments(const std::vector<std::string>& encrypted_data, 
                                             const std::vector<std::string>& doc_ids);
    
    std::string encryptIndex(const std::string& index_data);
    std::string decryptIndex(const std::string& encrypted_index);
    
    bool generateKey(const std::string& key_id);
    bool loadKey(const std::string& key_id, const std::string& key_path);
    bool saveKey(const std::string& key_id, const std::string& key_path);
    bool deleteKey(const std::string& key_id);
    
    bool rotateKey(const std::string& old_key_id, const std::string& new_key_id);
    bool setActiveKey(const std::string& key_id);
    
    void setEncryptionAlgorithm(const std::string& algorithm);
    void setKeySize(int key_size);
    void setIVSize(int iv_size);
    
    std::string getActiveKeyId() const;
    std::vector<std::string> getAvailableKeys() const;
    std::map<std::string, std::string> getEncryptionInfo() const;

private:
    std::string active_key_id_;
    std::map<std::string, std::vector<unsigned char>> keys_;
    std::string encryption_algorithm_;
    int key_size_;
    int iv_size_;
    std::string key_storage_path_;
    
    std::vector<unsigned char> generateRandomBytes(int length);
    std::string generateIV();
    std::string generateKey();
    
    std::string encryptAES(const std::string& plaintext, const std::vector<unsigned char>& key, 
                          const std::string& iv);
    std::string decryptAES(const std::string& encrypted_data, const std::vector<unsigned char>& key, 
                          const std::string& iv);
    
    std::vector<unsigned char> stringToBytes(const std::string& str);
    std::string bytesToString(const std::vector<unsigned char>& bytes);
    
    bool saveKeyToFile(const std::string& key_id, const std::string& file_path);
    bool loadKeyFromFile(const std::string& key_id, const std::string& file_path);
    
    bool validateKey(const std::vector<unsigned char>& key);
    bool validateIV(const std::string& iv);
};

#endif // ENCRYPTION_HANDLER_H
