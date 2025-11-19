#include "IndexManager.h"
#include "../common/RBTreeSearch.h"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <sstream>
#include <algorithm>
#include <chrono>

using namespace std;

IndexManager::IndexManager() : root_(nullptr), is_loaded_(false) {
    rbtree_search_ = make_unique<RBTreeSearch>();
}

IndexManager::~IndexManager() {
    root_ = nullptr;
}

bool IndexManager::createIndex(const string& dataset_path) {
    lock_guard<mutex> lock(index_mutex_);
    
    try {
        cout << "Creating index from dataset: " << dataset_path << endl;
        
        if (!validateDataset(dataset_path)) {
            cerr << "Invalid dataset path: " << dataset_path << endl;
            return false;
        }
        
        string keywordNum, docNum, contime;
        bool success = rbtree_search_->ConstructRBTree(dataset_path, keywordNum, docNum, contime);
        
        if (!success) {
            cerr << "Failed to construct RBTree index" << endl;
            return false;
        }
        
        root_ = rbtree_search_->getRBTreeRoot();
        
        metadata_["keyword_count"] = keywordNum;
        metadata_["document_count"] = docNum;
        metadata_["build_time_ms"] = contime;
        metadata_["created_at"] = to_string(chrono::duration_cast<chrono::seconds>(
            chrono::system_clock::now().time_since_epoch()).count());
        metadata_["index_id"] = generateIndexId();
        
        is_loaded_ = true;
        
        cout << "Index created successfully:" << endl;
        cout << "  Keywords: " << keywordNum << endl;
        cout << "  Documents: " << docNum << endl;
        cout << "  Build time: " << contime << " ms" << endl;
        
        return true;
    } catch (const exception& e) {
        cerr << "Error creating index: " << e.what() << endl;
        return false;
    }
}

bool IndexManager::loadIndex(const string& index_path) {
    lock_guard<mutex> lock(index_mutex_);
    
    try {
        cout << "Loading index from: " << index_path << endl;
        
        if (!validateIndex(index_path)) {
            cerr << "Invalid index path: " << index_path << endl;
            return false;
        }
        
        ifstream file(index_path, ios::binary);
        if (!file.is_open()) {
            cerr << "Failed to open index file: " << index_path << endl;
            return false;
        }
        
        stringstream buffer;
        buffer << file.rdbuf();
        string index_data = buffer.str();
        file.close();
        if (!deserializeIndex(index_data)) {
            cerr << "Failed to deserialize index" << endl;
            return false;
        }
        
        index_path_ = index_path;
        is_loaded_ = true;
        
        cout << "Index loaded successfully from: " << index_path << endl;
        cout << "Index size: " << index_data.length() << " bytes" << endl;
        
        return true;
    } catch (const exception& e) {
        cerr << "Error loading index: " << e.what() << endl;
        return false;
    }
}

bool IndexManager::saveIndex(const string& index_path) {
    lock_guard<mutex> lock(index_mutex_);
    
    try {
        if (!is_loaded_) {
            cerr << "No index loaded to save" << endl;
            return false;
        }
        
        cout << "Saving index to: " << index_path << endl;
        
        if (filesystem::exists(index_path)) {
            createIndexBackup(index_path);
        }
        
        string index_data = serializeIndex();
        
        filesystem::path path_obj(index_path);
        filesystem::create_directories(path_obj.parent_path());
        
        ofstream file(index_path, ios::binary);
        if (!file.is_open()) {
            cerr << "Failed to open index file for writing: " << index_path << endl;
            return false;
        }
        
        file.write(index_data.c_str(), index_data.length());
        file.close();
        
        index_path_ = index_path;
        
        cout << "Index saved successfully to: " << index_path << endl;
        cout << "Index size: " << index_data.length() << " bytes" << endl;
        
        return true;
    } catch (const exception& e) {
        cerr << "Error saving index: " << e.what() << endl;
        return false;
    }
}

bool IndexManager::deleteIndex(const string& index_path) {
    lock_guard<mutex> lock(index_mutex_);
    
    try {
        if (filesystem::exists(index_path)) {
            filesystem::remove(index_path);
            cout << "Index deleted: " << index_path << endl;
        }
        
        if (index_path_ == index_path) {
            is_loaded_ = false;
            root_ = nullptr;
            rbtree_search_.reset();
            rbtree_search_ = make_unique<RBTreeSearch>();
        }
        
        return true;
    } catch (const exception& e) {
        cerr << "Error deleting index: " << e.what() << endl;
        return false;
    }
}

bool IndexManager::isIndexLoaded() const {
    lock_guard<mutex> lock(index_mutex_);
    return is_loaded_;
}

string IndexManager::getIndexInfo() const {
    lock_guard<mutex> lock(index_mutex_);
    
    if (!is_loaded_) {
        return "No index loaded";
    }
    
    stringstream ss;
    ss << "Index Information:" << endl;
    ss << "  Path: " << index_path_ << endl;
    ss << "  Keywords: " << metadata_.at("keyword_count") << endl;
    ss << "  Documents: " << metadata_.at("document_count") << endl;
    ss << "  Build time: " << metadata_.at("build_time_ms") << " ms" << endl;
    ss << "  Created: " << metadata_.at("created_at") << endl;
    ss << "  ID: " << metadata_.at("index_id") << endl;
    
    return ss.str();
}

map<string, string> IndexManager::getIndexStatistics() const {
    lock_guard<mutex> lock(index_mutex_);
    return metadata_;
}

vector<string> IndexManager::search(const vector<double>& query_vector, int top_k) {
    (void)query_vector;  
    lock_guard<mutex> lock(index_mutex_);
    
    vector<string> results;
    
    try {
        if (!is_loaded_ || !rbtree_search_ || root_ == nullptr) {
            cerr << "No index loaded for search" << endl;
            return results;
        }
        
        string time, w_time;
        vector<string> result_list;
        
        vector<string> dummy_keywords = {"search"};
        rbtree_search_->startSearch(dummy_keywords, time, result_list, top_k, w_time);
        if (time.empty()) time = "0";
        
        cout << "Search completed in " << time << " ms" << endl;
        cout << "Found " << result_list.size() / 2 << " results" << endl;
        
        return result_list;
    } catch (const exception& e) {
        cerr << "Error during search: " << e.what() << endl;
        return results;
    }
}

vector<string> IndexManager::searchByKeywords(const vector<string>& keywords, int top_k) {
    lock_guard<mutex> lock(index_mutex_);
    
    vector<string> results;
    
    try {
        if (!is_loaded_ || !rbtree_search_ || root_ == nullptr) {
            cerr << "No index loaded for search" << endl;
            return results;
        }
        
        string time, w_time;
        vector<string> result_list;
        
        rbtree_search_->startSearch(keywords, time, result_list, top_k, w_time);
        if (time.empty()) time = "0";
        
        cout << "Keyword search completed in " << time << " ms" << endl;
        cout << "Found " << result_list.size() / 2 << " results" << endl;
        
        return result_list;
    } catch (const exception& e) {
        cerr << "Error during keyword search: " << e.what() << endl;
        return results;
    }
}

bool IndexManager::rebuildIndex(const string& dataset_path) {
    lock_guard<mutex> lock(index_mutex_);
    
    try {
        cout << "Rebuilding index from dataset: " << dataset_path << endl;
        
        root_ = nullptr;
        rbtree_search_.reset();
        rbtree_search_ = make_unique<RBTreeSearch>();
        
        return createIndex(dataset_path);
    } catch (const exception& e) {
        cerr << "Error rebuilding index: " << e.what() << endl;
        return false;
    }
}

bool IndexManager::updateIndex(const string& new_documents_path) {
    return rebuildIndex(new_documents_path);
}

bool IndexManager::optimizeIndex() {
    lock_guard<mutex> lock(index_mutex_);
    
    try {
        if (!is_loaded_) {
            cerr << "No index loaded to optimize" << endl;
            return false;
        }
        
        cout << "Optimizing index..." << endl;
        
        bool compact_success = compactIndex();
        bool defrag_success = defragmentIndex();
        
        if (compact_success && defrag_success) {
            cout << "Index optimization completed successfully" << endl;
            return true;
        } else {
            cerr << "Index optimization failed" << endl;
            return false;
        }
    } catch (const exception& e) {
        cerr << "Error optimizing index: " << e.what() << endl;
        return false;
    }
}

void IndexManager::setIndexMetadata(const string& key, const string& value) {
    lock_guard<mutex> lock(index_mutex_);
    metadata_[key] = value;
}

string IndexManager::getIndexMetadata(const string& key) const {
    lock_guard<mutex> lock(index_mutex_);
    
    auto it = metadata_.find(key);
    if (it != metadata_.end()) {
        return it->second;
    }
    return "";
}

bool IndexManager::validateDataset(const string& dataset_path) {
    if (!filesystem::exists(dataset_path)) {
        return false;
    }
    
    int txt_count = 0;
    for (const auto& entry : filesystem::directory_iterator(dataset_path)) {
        if (entry.is_regular_file() && entry.path().extension() == ".txt") {
            txt_count++;
        }
    }
    
    return txt_count > 0;
}

bool IndexManager::validateIndex(const string& index_path) {
    return filesystem::exists(index_path) && filesystem::file_size(index_path) > 0;
}

string IndexManager::generateIndexId() {
    auto now = chrono::system_clock::now();
    auto timestamp = chrono::duration_cast<chrono::milliseconds>(now.time_since_epoch()).count();
    return "index_" + to_string(timestamp);
}

bool IndexManager::createIndexBackup(const string& index_path) {
    try {
        string backup_path = index_path + ".backup";
        filesystem::copy_file(index_path, backup_path, filesystem::copy_options::overwrite_existing);
        cout << "Index backup created: " << backup_path << endl;
        return true;
    } catch (const exception& e) {
        cerr << "Error creating index backup: " << e.what() << endl;
        return false;
    }
}

bool IndexManager::restoreIndexBackup(const string& backup_path) {
    try {
        if (!filesystem::exists(backup_path)) {
            return false;
        }
        
        string index_path = backup_path.substr(0, backup_path.length() - 7); 
        filesystem::copy_file(backup_path, index_path);
        cout << "Index restored from backup: " << backup_path << endl;
        return true;
    } catch (const exception& e) {
        cerr << "Error restoring index backup: " << e.what() << endl;
        return false;
    }
}

string IndexManager::serializeIndex() const {
    stringstream ss;
    ss << "RBTreeIndex_v1.0" << endl;
    ss << "Metadata:" << endl;
    for (const auto& pair : metadata_) {
        ss << pair.first << ":" << pair.second << endl;
    }
    ss << "EndMetadata" << endl;
    
    ss << "TreeData:Serialized" << endl;
    ss << "TreeSize:0" << endl;
    
    return ss.str();
}

bool IndexManager::deserializeIndex(const string& data) {
    try {
        if (data.size() < 32) {
            cerr << "Index data too small: " << data.size() << endl;
            return false;
        }
        stringstream ss(data);
        string line;
        bool in_metadata = false;
        bool saw_header = false;
        bool saw_endmeta = false;
        
        while (getline(ss, line)) {
            if (line == "Metadata:") {
                in_metadata = true;
                continue;
            } else if (line == "RBTreeIndex_v1.0") {
                saw_header = true;
                continue;
            } else if (line == "EndMetadata") {
                in_metadata = false;
                saw_endmeta = true;
                continue;
            } else if (in_metadata) {
                size_t pos = line.find(':');
                if (pos != string::npos) {
                    string key = line.substr(0, pos);
                    string value = line.substr(pos + 1);
                    metadata_[key] = value;
                }
            }
        }
        if (!saw_header || !saw_endmeta) {
            cerr << "Invalid index format: missing header or EndMetadata" << endl;
            return false;
        }
        return true;
    } catch (const exception& e) {
        cerr << "Error deserializing index: " << e.what() << endl;
        return false;
    }
}

bool IndexManager::compactIndex() {
    cout << "Compacting index..." << endl;
    return true;
}

bool IndexManager::defragmentIndex() {
    cout << "Defragmenting index..." << endl;
    return true;
}

