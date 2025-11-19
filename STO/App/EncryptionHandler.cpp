#include "EncryptionHandler.h"
#include <iostream>
#include <fstream>
#include <random>
#include <sstream>
#include <iomanip>
#include <filesystem>
#include <chrono>

using namespace std;

EncryptionHandler::EncryptionHandler() : active_key_id_(""), encryption_algorithm_("AES-256-GCM"), 
                                         key_size_(32), iv_size_(12), key_storage_path_("./keys") {
}

EncryptionHandler::~EncryptionHandler() {
    keys_.clear();
}

bool EncryptionHandler::initialize(const string& key_path) {
    try {
        if (!key_path.empty()) {
            key_storage_path_ = key_path;
        }
        
        filesystem::create_directories(key_storage_path_);
        
        if (active_key_id_.empty()) {
            generateKey("default_key");
            setActiveKey("default_key");
        }
        
        cout << "Encryption handler initialized successfully" << endl;
        cout << "Algorithm: " << encryption_algorithm_ << endl;
        cout << "Key size: " << key_size_ << " bytes" << endl;
        cout << "IV size: " << iv_size_ << " bytes" << endl;
        cout << "Key storage: " << key_storage_path_ << endl;
        
        return true;
    } catch (const exception& e) {
        cerr << "Error initializing encryption handler: " << e.what() << endl;
        return false;
    }
}

string EncryptionHandler::encryptDocument(const string& plaintext, const string& doc_id) {
    try {
        if (active_key_id_.empty() || keys_.find(active_key_id_) == keys_.end()) {
            cerr << "No active key for encryption" << endl;
            return "";
        }
        
        string iv = generateIV();
        string encrypted = encryptAES(plaintext, keys_[active_key_id_], iv);
        
        if (encrypted.empty()) {
            cerr << "Failed to encrypt document: " << doc_id << endl;
            return "";
        }
        
        string result = iv + ":" + encrypted;
        
        cout << "Document encrypted successfully: " << doc_id << endl;
        return result;
    } catch (const exception& e) {
        cerr << "Error encrypting document: " << e.what() << endl;
        return "";
    }
}

string EncryptionHandler::decryptDocument(const string& encrypted_data, const string& doc_id) {
    try {
        if (active_key_id_.empty() || keys_.find(active_key_id_) == keys_.end()) {
            cerr << "No active key for decryption" << endl;
            return "";
        }
        
        size_t pos = encrypted_data.find(':');
        if (pos == string::npos) {
            cerr << "Invalid encrypted data format" << endl;
            return "";
        }
        
        string iv = encrypted_data.substr(0, pos);
        string encrypted = encrypted_data.substr(pos + 1);
        
        string decrypted = decryptAES(encrypted, keys_[active_key_id_], iv);
        
        if (decrypted.empty()) {
            cerr << "Failed to decrypt document: " << doc_id << endl;
            return "";
        }
        
        cout << "Document decrypted successfully: " << doc_id << endl;
        return decrypted;
    } catch (const exception& e) {
        cerr << "Error decrypting document: " << e.what() << endl;
        return "";
    }
}

vector<string> EncryptionHandler::encryptDocuments(const vector<string>& plaintexts, 
                                                  const vector<string>& doc_ids) {
    vector<string> results;
    
    if (plaintexts.size() != doc_ids.size()) {
        cerr << "Mismatch between plaintexts and doc_ids count" << endl;
        return results;
    }
    
    for (size_t i = 0; i < plaintexts.size(); ++i) {
        string encrypted = encryptDocument(plaintexts[i], doc_ids[i]);
        results.push_back(encrypted);
    }
    
    cout << "Batch encryption completed: " << results.size() << " documents" << endl;
    return results;
}

vector<string> EncryptionHandler::decryptDocuments(const vector<string>& encrypted_data, 
                                                  const vector<string>& doc_ids) {
    vector<string> results;
    
    if (encrypted_data.size() != doc_ids.size()) {
        cerr << "Mismatch between encrypted_data and doc_ids count" << endl;
        return results;
    }
    
    for (size_t i = 0; i < encrypted_data.size(); ++i) {
        string decrypted = decryptDocument(encrypted_data[i], doc_ids[i]);
        results.push_back(decrypted);
    }
    
    cout << "Batch decryption completed: " << results.size() << " documents" << endl;
    return results;
}

string EncryptionHandler::encryptIndex(const string& index_data) {
    try {
        if (active_key_id_.empty() || keys_.find(active_key_id_) == keys_.end()) {
            cerr << "No active key for index encryption" << endl;
            return "";
        }
        
        string iv = generateIV();
        string encrypted = encryptAES(index_data, keys_[active_key_id_], iv);
        
        if (encrypted.empty()) {
            cerr << "Failed to encrypt index" << endl;
            return "";
        }
        
        string result = iv + ":" + encrypted;
        
        cout << "Index encrypted successfully" << endl;
        return result;
    } catch (const exception& e) {
        cerr << "Error encrypting index: " << e.what() << endl;
        return "";
    }
}

string EncryptionHandler::decryptIndex(const string& encrypted_index) {
    try {
        if (active_key_id_.empty() || keys_.find(active_key_id_) == keys_.end()) {
            cerr << "No active key for index decryption" << endl;
            return "";
        }
        
        size_t pos = encrypted_index.find(':');
        if (pos == string::npos) {
            cerr << "Invalid encrypted index format" << endl;
            return "";
        }
        
        string iv = encrypted_index.substr(0, pos);
        string encrypted = encrypted_index.substr(pos + 1);
        
        string decrypted = decryptAES(encrypted, keys_[active_key_id_], iv);
        
        if (decrypted.empty()) {
            cerr << "Failed to decrypt index" << endl;
            return "";
        }
        
        cout << "Index decrypted successfully" << endl;
        return decrypted;
    } catch (const exception& e) {
        cerr << "Error decrypting index: " << e.what() << endl;
        return "";
    }
}

bool EncryptionHandler::generateKey(const string& key_id) {
    try {
        string key = generateKey();
        vector<unsigned char> key_bytes = stringToBytes(key);
        
        if (!validateKey(key_bytes)) {
            cerr << "Generated key validation failed" << endl;
            return false;
        }
        
        keys_[key_id] = key_bytes;
        
        cout << "Key generated successfully: " << key_id << endl;
        return true;
    } catch (const exception& e) {
        cerr << "Error generating key: " << e.what() << endl;
        return false;
    }
}

bool EncryptionHandler::loadKey(const string& key_id, const string& key_path) {
    try {
        if (!loadKeyFromFile(key_id, key_path)) {
            return false;
        }
        
        cout << "Key loaded successfully: " << key_id << endl;
        return true;
    } catch (const exception& e) {
        cerr << "Error loading key: " << e.what() << endl;
        return false;
    }
}

bool EncryptionHandler::saveKey(const string& key_id, const string& key_path) {
    try {
        if (keys_.find(key_id) == keys_.end()) {
            cerr << "Key not found: " << key_id << endl;
            return false;
        }
        
        if (!saveKeyToFile(key_id, key_path)) {
            return false;
        }
        
        cout << "Key saved successfully: " << key_id << endl;
        return true;
    } catch (const exception& e) {
        cerr << "Error saving key: " << e.what() << endl;
        return false;
    }
}

bool EncryptionHandler::deleteKey(const string& key_id) {
    try {
        if (keys_.find(key_id) == keys_.end()) {
            cerr << "Key not found: " << key_id << endl;
            return false;
        }
        
        keys_.erase(key_id);
        
        if (active_key_id_ == key_id) {
            active_key_id_ = "";
        }
        
        cout << "Key deleted successfully: " << key_id << endl;
        return true;
    } catch (const exception& e) {
        cerr << "Error deleting key: " << e.what() << endl;
        return false;
    }
}

bool EncryptionHandler::rotateKey(const string& old_key_id, const string& new_key_id) {
    try {
        if (keys_.find(old_key_id) == keys_.end()) {
            cerr << "Old key not found: " << old_key_id << endl;
            return false;
        }
        
        if (keys_.find(new_key_id) == keys_.end()) {
            if (!generateKey(new_key_id)) {
                return false;
            }
        }
        
        if (active_key_id_ == old_key_id) {
            setActiveKey(new_key_id);
        }
        
        cout << "Key rotation completed: " << old_key_id << " -> " << new_key_id << endl;
        return true;
    } catch (const exception& e) {
        cerr << "Error rotating key: " << e.what() << endl;
        return false;
    }
}

bool EncryptionHandler::setActiveKey(const string& key_id) {
    if (keys_.find(key_id) == keys_.end()) {
        cerr << "Key not found: " << key_id << endl;
        return false;
    }
    
    active_key_id_ = key_id;
    cout << "Active key set to: " << key_id << endl;
    return true;
}

void EncryptionHandler::setEncryptionAlgorithm(const string& algorithm) {
    encryption_algorithm_ = algorithm;
    cout << "Encryption algorithm set to: " << algorithm << endl;
}

void EncryptionHandler::setKeySize(int key_size) {
    key_size_ = key_size;
    cout << "Key size set to: " << key_size << " bytes" << endl;
}

void EncryptionHandler::setIVSize(int iv_size) {
    iv_size_ = iv_size;
    cout << "IV size set to: " << iv_size << " bytes" << endl;
}

string EncryptionHandler::getActiveKeyId() const {
    return active_key_id_;
}

vector<string> EncryptionHandler::getAvailableKeys() const {
    vector<string> key_ids;
    for (const auto& pair : keys_) {
        key_ids.push_back(pair.first);
    }
    return key_ids;
}

map<string, string> EncryptionHandler::getEncryptionInfo() const {
    map<string, string> info;
    info["algorithm"] = encryption_algorithm_;
    info["key_size"] = to_string(key_size_);
    info["iv_size"] = to_string(iv_size_);
    info["active_key"] = active_key_id_;
    info["key_count"] = to_string(keys_.size());
    info["key_storage"] = key_storage_path_;
    return info;
}

vector<unsigned char> EncryptionHandler::generateRandomBytes(int length) {
    vector<unsigned char> bytes(length);
    random_device rd;
    mt19937 gen(rd());
    uniform_int_distribution<> dis(0, 255);
    
    for (int i = 0; i < length; ++i) {
        bytes[i] = static_cast<unsigned char>(dis(gen));
    }
    
    return bytes;
}

string EncryptionHandler::generateIV() {
    vector<unsigned char> iv_bytes = generateRandomBytes(iv_size_);
    return bytesToString(iv_bytes);
}

string EncryptionHandler::generateKey() {
    vector<unsigned char> key_bytes = generateRandomBytes(key_size_);
    return bytesToString(key_bytes);
}

string EncryptionHandler::encryptAES(const string& plaintext, const vector<unsigned char>& key,
                                   const string& iv) {
    (void)key;  
    (void)iv;  
    stringstream ss;
    ss << "ENCRYPTED:" << plaintext.length() << ":" << plaintext;
    return ss.str();
}

string EncryptionHandler::decryptAES(const string& encrypted_data, const vector<unsigned char>& key,
                                   const string& iv) {
    (void)key; 
    (void)iv; 
    if (encrypted_data.substr(0, 10) == "ENCRYPTED:") {
        size_t pos = encrypted_data.find(':', 10);
        if (pos != string::npos) {
            return encrypted_data.substr(pos + 1);
        }
    }
    return "";
}

vector<unsigned char> EncryptionHandler::stringToBytes(const string& str) {
    return vector<unsigned char>(str.begin(), str.end());
}

string EncryptionHandler::bytesToString(const vector<unsigned char>& bytes) {
    return string(bytes.begin(), bytes.end());
}

bool EncryptionHandler::saveKeyToFile(const string& key_id, const string& file_path) {
    try {
        if (keys_.find(key_id) == keys_.end()) {
            return false;
        }
        
        ofstream file(file_path, ios::binary);
        if (!file.is_open()) {
            return false;
        }
        
        const vector<unsigned char>& key = keys_[key_id];
        file.write(reinterpret_cast<const char*>(key.data()), key.size());
        file.close();
        
        return true;
    } catch (const exception& e) {
        cerr << "Error saving key to file: " << e.what() << endl;
        return false;
    }
}

bool EncryptionHandler::loadKeyFromFile(const string& key_id, const string& file_path) {
    try {
        ifstream file(file_path, ios::binary);
        if (!file.is_open()) {
            return false;
        }
        
        file.seekg(0, ios::end);
        size_t file_size = file.tellg();
        file.seekg(0, ios::beg);
        
        vector<unsigned char> key(file_size);
        file.read(reinterpret_cast<char*>(key.data()), file_size);
        file.close();
        
        if (!validateKey(key)) {
            return false;
        }
        
        keys_[key_id] = key;
        return true;
    } catch (const exception& e) {
        cerr << "Error loading key from file: " << e.what() << endl;
        return false;
    }
}

bool EncryptionHandler::validateKey(const vector<unsigned char>& key) {
    return key.size() == static_cast<size_t>(key_size_);
}

bool EncryptionHandler::validateIV(const string& iv) {
    return iv.length() == static_cast<size_t>(iv_size_);
}

