#include "StorageService.h"
#include "../common/RBTreeSearch.h"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <thread>
#include <chrono>
#include <sstream>
#include <cstring>
#include <random>
#include <algorithm>
#include <unordered_map>

using namespace std;
namespace {
    bool preprocessPlainDocuments(const std::string& src_dir,
                                  const std::string& dst_dir,
                                  const map<string,int>& dict) {
        try {
            std::error_code ec; std::filesystem::remove_all(dst_dir, ec);
            std::filesystem::create_directories(dst_dir);

            for (const auto& entry : std::filesystem::directory_iterator(src_dir)) {
                if (!entry.is_regular_file()) continue;
                std::ifstream in(entry.path(), std::ios::binary);
                if (!in.is_open()) continue;
                std::stringstream ss; ss << in.rdbuf(); in.close();
                std::string text = ss.str();

                std::unordered_map<std::string,int> seen;
                std::string token; token.reserve(32);
                auto flushToken = [&](){
                    if (token.empty()) return;
                    if (dict.empty()) {
                        seen[token] = 1;
                    } else {
                        auto it = dict.find(token);
                        if (it != dict.end()) seen[token] = 1;
                    }
                    token.clear();
                };
                for (unsigned char ch : text) {
                    if (std::isalnum(ch)) {
                        token.push_back((char)std::tolower(ch));
                    } else {
                        flushToken();
                    }
                }
                flushToken();

                std::filesystem::path outPath = std::filesystem::path(dst_dir)/entry.path().filename();
                std::ofstream out(outPath, std::ios::binary);
                if (!out.is_open()) continue;
                for (const auto& kv : seen) {
                    out << kv.first << " " << 1 << "\n";
                }
                out.close();
            }
            return true;
        } catch (const std::exception& e) {
            std::cerr << "preprocessPlainDocuments error: " << e.what() << std::endl;
            return false;
        }
    }
}

StorageService::StorageService() : storage_path_(""), port_(8001), max_connections_(100), 
                                   is_running_(false), rbtree_search_(nullptr), rbtree_root_(nullptr) {
}

StorageService::~StorageService() {
    cleanup();
}

bool StorageService::initialize(const string& storage_path, int port, int max_connections) {
    storage_path_ = storage_path;
    port_ = port;
    max_connections_ = max_connections;
    
    if (!createStorageDirectory()) {
        cerr << "Failed to create storage directory: " << storage_path_ << endl;
        return false;
    }
    
    rbtree_search_ = make_unique<RBTreeSearch>();
    
    if (!loadExistingIndex()) {
        cout << "No existing index found, will create new one when needed" << endl;
    }
    
    cout << "Storage service initialized successfully" << endl;
    cout << "Storage path: " << storage_path_ << endl;
    cout << "Port: " << port_ << endl;
    cout << "Max connections: " << max_connections_ << endl;
    (void)ensureDatasetDirectories();
    
    return true;
}
std::string StorageService::datasetRoot() const {
    if (active_dataset_id_.empty()) return storage_path_;
    return storage_path_ + "/" + active_dataset_id_;
}

bool StorageService::ensureDatasetDirectories() {
    try {
        std::string root = datasetRoot();
        filesystem::create_directories(root);
        filesystem::create_directories(root + "/index");
        filesystem::create_directories(root + "/data");
        filesystem::create_directories(root + "/dec_data");
        filesystem::create_directories(root + "/keys");
        filesystem::create_directories(root + "/backup");
        return true;
    } catch (const std::exception& e) {
        cerr << "Error creating dataset directories: " << e.what() << endl;
        return false;
    }
}

void StorageService::setActiveDataset(const std::string& dataset_id) {
    std::cerr << "[STO] setActiveDataset: switching from '" << active_dataset_id_ 
              << "' to '" << dataset_id << "'" << std::endl;
    active_dataset_id_ = dataset_id;
    (void)ensureDatasetDirectories();
    
    (void)ensureDictIdfLoadedFromDisk();
    
    bool loaded = loadExistingIndex();
    std::cerr << "[STO] setActiveDataset: index load " << (loaded ? "OK" : "FAILED") 
              << " for dataset '" << dataset_id << "'" << std::endl;
}


void StorageService::start() {
    cout << "Starting storage service..." << endl;
}

void StorageService::stop() {
    cout << "Stopping storage service..." << endl;
    saveIndex();
    cleanup();
}

bool StorageService::isRunning() const {
    return true; 
}

bool StorageService::storeIndex(const string& index_data) {
    try {
        string index_file = getIndexFilePath();
        ofstream file(index_file, ios::binary);
        if (!file.is_open()) {
            cerr << "Failed to open index file for writing: " << index_file << endl;
            return false;
        }
        
        file.write(index_data.c_str(), index_data.length());
        file.close();
        
        cout << "Index stored successfully to: " << index_file << endl;
        return true;
    } catch (const exception& e) {
        cerr << "Error storing index: " << e.what() << endl;
        return false;
    }
}

namespace {
    std::string sanitizeDocumentId(const std::string& doc_id) {
        std::string sanitized = doc_id;
        std::replace(sanitized.begin(), sanitized.end(), '\\', '/');
        while (sanitized.find("../") != std::string::npos) {
            sanitized.erase(sanitized.find("../"), 3);
        }
        std::replace(sanitized.begin(), sanitized.end(), '/', '_');
        return sanitized;
    }
}

bool StorageService::storeDocument(const string& doc_id, const string& encrypted_data) {
    try {
        string sanitized_id = sanitizeDocumentId(doc_id);
        string doc_file = getDocumentFilePath(sanitized_id);
        
        filesystem::path doc_path(doc_file);
        filesystem::create_directories(doc_path.parent_path());
        
        ofstream file(doc_file, ios::binary);
        if (!file.is_open()) {
            cerr << "Failed to open document file for writing: " << doc_file << endl;
            return false;
        }
        
        file.write(encrypted_data.c_str(), encrypted_data.length());
        file.close();
        
        cout << "Document stored successfully: " << sanitized_id << endl;
        return true;
    } catch (const exception& e) {
        cerr << "Error storing document: " << e.what() << endl;
        return false;
    }
}

string StorageService::retrieveDocument(const string& doc_id) {
    try {
        string sanitized_id = sanitizeDocumentId(doc_id);
        string doc_file = getDocumentFilePath(sanitized_id);
        
        if (!filesystem::exists(doc_file)) {
            cerr << "Document not found: " << doc_id << endl;
            return "";
        }
        
        ifstream file(doc_file, ios::binary);
        if (!file.is_open()) {
            cerr << "Failed to open document file for reading: " << doc_file << endl;
            return "";
        }
        
        stringstream buffer;
        buffer << file.rdbuf();
        file.close();
        
        return buffer.str();
    } catch (const exception& e) {
        cerr << "Error retrieving document: " << e.what() << endl;
        return "";
    }
}

bool StorageService::buildIndex(const string& dataset_path) {
    try {
        cout << "Building index from dataset: " << dataset_path << endl;
        
        if (!filesystem::exists(dataset_path)) {
            cerr << "Dataset path does not exist: " << dataset_path << endl;
            return false;
        }
        
        bool has_preloaded_dict = false;
        if (rbtree_search_) {
            auto dict = rbtree_search_->getDictionary();
            auto idf = rbtree_search_->getIDFValues();
            has_preloaded_dict = (!dict.empty() && !idf.empty() && dict.size() == idf.size());
            if (has_preloaded_dict) {
                cout << "[STO] Using pre-loaded dictionary (" << dict.size() << " terms) from allWordsIDF.txt" << endl;
            }
        }
        
        string keywordNum, docNum, contime;
        bool success = rbtree_search_->ConstructRBTree(dataset_path, keywordNum, docNum, contime);
        
        if (!success) {
            cerr << "Failed to construct RBTree index" << endl;
            return false;
        }
        
        if (has_preloaded_dict) {
            cout << "[STO] Re-loading dictionary/IDF from disk after index build..." << endl;
            (void)ensureDictIdfLoadedFromDisk();
        }
        
        rbtree_root_ = rbtree_search_->getRBTreeRoot();
        
        cout << "Index built successfully:" << endl;
        cout << "  Keywords: " << keywordNum << endl;
        cout << "  Documents: " << docNum << endl;
        cout << "  Build time: " << contime << " ms" << endl;
        try { last_doc_count_ = std::stoi(docNum); } catch(...) { last_doc_count_ = 0; }
        try { last_build_ms_ = std::stoll(contime); } catch(...) { last_build_ms_ = 0; }

        last_enc_ms_tree_ = 0;
        if (rbtree_root_) {
            last_enc_ms_tree_ = rbtree_search_->measureEncTreeSplitMsEphemeral();
            std::cerr << "[STO] EncTree split time (ephemeral): " << last_enc_ms_tree_ << " ms" << std::endl;
        }
        
        if (!saveIndex()) {
            cerr << "Failed to save index to disk" << endl;
            return false;
        }
        (void)writeEncryptedIndexToDisk();
        
        return true;
    } catch (const exception& e) {
        cerr << "Error building index: " << e.what() << endl;
        return false;
    }
}

vector<string> StorageService::searchIndex(const vector<double>& query_vector, int top_k) {
    vector<string> results;
    
    try {
        if (!rbtree_search_) {
            cerr << "RBTree search not initialized" << endl;
            return results;
        }
        
        rbtree_search_->setKeywordNum(query_vector.size());
        
        string time, w_time;
        vector<string> result_list;
        
        vector<string> dummy_keywords = {"dummy"}; // 占位符
        rbtree_search_->startSearch(dummy_keywords, time, result_list, top_k, w_time);
        
        cout << "Search completed in " << time << " ms" << endl;
        cout << "Found " << result_list.size() / 2 << " results" << endl;
        
        return result_list;
    } catch (const exception& e) {
        cerr << "Error searching index: " << e.what() << endl;
        return results;
    }
}

vector<string> StorageService::searchEncrypted(const vector<double>& trapdoor, int top_k) {
    vector<string> results;
    try {
        std::cerr << "[STO] searchEncrypted: active_dataset='" << active_dataset_id_ 
                  << "', trapdoor_size=" << trapdoor.size() << ", top_k=" << top_k << std::endl;
        if (!rbtree_search_) {
            cerr << "[STO] ERROR: RBTree search not initialized for dataset '" << active_dataset_id_ << "'" << endl;
            return results;
        }

        string time;
        vector<string> result_list;
        rbtree_search_->startSearchWithTrapdoor(trapdoor, time, result_list, top_k);
        cout << "[STO] Encrypted search completed in " << time << " ms for dataset '" << active_dataset_id_ << "'" << endl;
        cout << "[STO] Found " << result_list.size() / 2 << " results" << endl;
        if (!result_list.empty()) {
            std::cerr << "[STO] First result: " << result_list[0] << std::endl;
        }
        return result_list;
    } catch (const exception& e) {
        cerr << "Error encrypted searching: " << e.what() << endl;
        return results;
    }
}

vector<string> StorageService::searchByKeywords(const vector<string>& keywords, int top_k) {
    vector<string> results;
    try {
        if (!rbtree_search_) {
            cerr << "RBTree search not initialized" << endl;
            return results;
        }

        string time, w_time;
        vector<string> result_list;
        rbtree_search_->startSearch(keywords, time, result_list, top_k, w_time);

        cout << "Keyword search completed in " << time << " ms" << endl;
        cout << "Found " << result_list.size() / 2 << " results" << endl;
        return result_list;
    } catch (const exception& e) {
        cerr << "Error searching by keywords: " << e.what() << endl;
        return results;
    }
}

map<string, string> StorageService::getStatistics() const {
    map<string, string> stats;
    
    if (rbtree_search_) {
        auto dict = rbtree_search_->getDictionary();
        auto idf = rbtree_search_->getIDFValues();
        
        stats["keyword_count"] = to_string(dict.size());
        stats["idf_count"] = to_string(idf.size());
        stats["keyword_num"] = to_string(rbtree_search_->getKeywordNum());
        stats["document_count"] = to_string(last_doc_count_);
    }
    stats["last_build_ms"] = std::to_string(last_build_ms_);
    
    stats["storage_path"] = storage_path_;
    stats["port"] = to_string(port_);
    stats["max_connections"] = to_string(max_connections_);
    
    return stats;
}

void StorageService::cleanup() {
    if (rbtree_search_) {
        rbtree_search_.reset();
    }
    rbtree_root_ = nullptr;
}

void StorageService::runService() {
    while (true) {
        this_thread::sleep_for(chrono::seconds(1));
    }
}

bool StorageService::loadExistingIndex() {
    try {
        string index_file = getIndexFilePath();
        
        if (!filesystem::exists(index_file)) {
            return false;
        }
        
        ifstream file(index_file, ios::binary);
        if (!file.is_open()) {
            return false;
        }
        
        stringstream buffer;
        buffer << file.rdbuf();
        string index_data = buffer.str();
        file.close();
        
        cout << "Loaded existing index from: " << index_file << endl;
        cout << "Index size: " << index_data.length() << " bytes" << endl;
        
        return true;
    } catch (const exception& e) {
        cerr << "Error loading existing index: " << e.what() << endl;
        return false;
    }
}

bool StorageService::saveIndex() {
    try {
        if (!rbtree_search_) {
            cout << "No index to save" << endl;
            return true;
        }
        
        string index_data = serializeIndex();
        
        return storeIndex(index_data);
    } catch (const exception& e) {
        cerr << "Error saving index: " << e.what() << endl;
        return false;
    }
}

bool StorageService::writeEncryptedIndexToDisk() {
    try {
        if (!rbtree_root_ || !rbtree_search_) return false;
        namespace fs = std::filesystem;
        std::string out_dir = datasetRoot() + "/index_enc";
        fs::create_directories(out_dir);
        std::string out_file = out_dir + "/tree.dat";
        std::ofstream out(out_file, std::ios::binary);
        if (!out.is_open()) return false;

        std::vector<int> svec = getArraySVector();
        if (svec.empty()) {
            out.close();
            return false;
        }

        std::mt19937 rng(static_cast<unsigned int>(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::uniform_real_distribution<double> dist(0.0, 1.0);

        std::function<void(RBTreeNode*)> dfs = [&](RBTreeNode* n){
            if (!n) return;
            const std::vector<double>& src = n->m_Data;
            const size_t limit = std::min(src.size(), static_cast<size_t>(svec.size()));
            std::vector<double> m1_Data(src.begin(), src.begin() + limit);
            std::vector<double> m2_Data(src.begin(), src.begin() + limit);
            for (size_t i = 0; i < limit; ++i) {
                if (!svec[i]) {
                    double ran = dist(rng);
                    m1_Data[i] = ran;
                    m2_Data[i] = m2_Data[i] - ran;
                }
            }
            uint32_t len = static_cast<uint32_t>(limit);
            out.write(reinterpret_cast<const char*>(&len), sizeof(len));
            if (len > 0) {
                out.write(reinterpret_cast<const char*>(m1_Data.data()), static_cast<std::streamsize>(sizeof(double) * len));
                out.write(reinterpret_cast<const char*>(m2_Data.data()), static_cast<std::streamsize>(sizeof(double) * len));
            }
            dfs(n->leftChild);
            dfs(n->rightChild);
        };
        dfs(rbtree_root_);
        out.close();
        return true;
    } catch (const std::exception& e) {
        std::cerr << "[STO] writeEncryptedIndexToDisk error: " << e.what() << std::endl;
        return false;
    }
}

bool StorageService::createStorageDirectory() {
    try {
        filesystem::create_directories(storage_path_);
        filesystem::create_directories(storage_path_ + "/index");
        filesystem::create_directories(storage_path_ + "/documents");
        filesystem::create_directories(storage_path_ + "/backup");
        
        cout << "Storage directories created: " << storage_path_ << endl;
        return true;
    } catch (const exception& e) {
        cerr << "Error creating storage directories: " << e.what() << endl;
        return false;
    }
}

string StorageService::getIndexFilePath() const {
    return datasetRoot() + "/index/rbtree_index.dat";
}

string StorageService::getDocumentFilePath(const string& doc_id) const {
    return datasetRoot() + "/dec_data/" + doc_id;
}

string StorageService::serializeIndex() {
    stringstream ss;
    ss << "RBTreeIndex:" << endl;
    ss << "KeywordNum:" << (rbtree_search_ ? rbtree_search_->getKeywordNum() : 0) << endl;
    ss << "DictionarySize:" << (rbtree_search_ ? rbtree_search_->getDictionary().size() : 0) << endl;
    ss << "IDFSize:" << (rbtree_search_ ? rbtree_search_->getIDFValues().size() : 0) << endl;
    
    return ss.str();
}

std::string StorageService::getDocumentsDir() const {
    return datasetRoot() + "/data";
}

bool StorageService::buildIndexFromUploads() {
    try {
        std::string docs_dir = getDocumentsDir();
        std::cerr << "[STO] buildIndexFromUploads: docs_dir=" << docs_dir << std::endl;
        
        std::vector<std::string> doc_files;
        if (std::filesystem::exists(docs_dir)) {
            for (const auto& entry : std::filesystem::directory_iterator(docs_dir)) {
                if (entry.is_regular_file()) {
                    std::string fname = entry.path().filename().string();
                    if (fname != "allWordsIDF.txt") {
                        doc_files.push_back(entry.path().string());
                    }
                }
            }
        }
        
        if (doc_files.empty()) {
            std::cerr << "[STO] No documents in " << docs_dir << ", will build empty index with dictionary only" << std::endl;
            if (!ensureDictIdfLoadedFromDisk()) {
                std::cerr << "[STO] ERROR: No dictionary/IDF available, cannot build index" << std::endl;
                return false;
            }
            if (!rbtree_search_) rbtree_search_ = std::make_unique<RBTreeSearch>();
            
            auto dict = rbtree_search_->getDictionary();
            auto idf = rbtree_search_->getIDFValues();
            if (dict.empty() || idf.empty()) {
                std::cerr << "[STO] ERROR: Dictionary/IDF not loaded properly" << std::endl;
                return false;
            }
            
            rbtree_root_ = nullptr;
            last_doc_count_ = 0;
            std::cerr << "[STO] Empty index created (dictionary-only mode) with " 
                      << dict.size() << " terms" << std::endl;
            
            if (!saveIndex()) {
                std::cerr << "[STO] Warning: Failed to save empty index" << std::endl;
            }
            return true;
        }
        if (!rbtree_search_) rbtree_search_ = std::make_unique<RBTreeSearch>();
        (void)ensureDictIdfLoadedFromDisk();

        std::cerr << "[STO] Build index from docs_dir with preloaded dict/IDF (if any): " << docs_dir << std::endl;
        return buildIndex(docs_dir);
    } catch (const std::exception& e) {
        std::cerr << "[STO] buildIndexFromUploads error: " << e.what() << std::endl;
        return false;
    }
}

bool StorageService::buildIndexFromUploads(int max_docs) {
    try {
        if (max_docs <= 0) return buildIndexFromUploads();
        std::string docs_dir = getDocumentsDir();
        std::cerr << "[STO] buildIndexFromUploads(limit) docs_dir=" << docs_dir
                  << " max_docs=" << max_docs << std::endl;

        std::vector<std::filesystem::path> files;
        if (std::filesystem::exists(docs_dir)) {
            for (const auto& entry : std::filesystem::directory_iterator(docs_dir)) {
                if (entry.is_regular_file()) files.push_back(entry.path());
            }
        }
        if (files.empty()) {
            return buildIndexFromUploads(); 
        }
        if ((int)files.size() > max_docs) files.resize(max_docs);

        if (!rbtree_search_) rbtree_search_ = std::make_unique<RBTreeSearch>();
        (void)ensureDictIdfLoadedFromDisk();
        std::string tmp_pick = storage_path_ + "/tmp_pick";
        std::error_code ec; std::filesystem::remove_all(tmp_pick, ec); std::filesystem::create_directories(tmp_pick);
        for (const auto& p : files) {
            std::filesystem::copy_file(p, std::filesystem::path(tmp_pick)/p.filename(),
                                       std::filesystem::copy_options::overwrite_existing, ec);
        }
        bool ok = buildIndex(tmp_pick);
        std::filesystem::remove_all(tmp_pick, ec);
        return ok;
    } catch (const std::exception& e) {
        std::cerr << "[STO] buildIndexFromUploads(limit) error: " << e.what() << std::endl;
        return false;
    }
}

bool StorageService::applyDictIdf(const string& file_content, const std::vector<uint8_t>* array_s_override) {
    try {
        if (!rbtree_search_) rbtree_search_ = make_unique<RBTreeSearch>();
        map<string,int> dictPos; map<string,double> idfMap; vector<string> ordered;
        std::istringstream iss(file_content);
        std::string line;
        while (std::getline(iss, line)) {
            if (line.empty()) continue;
            std::istringstream ls(line);
            std::string w; double v;
            if (!(ls >> w >> v)) continue;
            ordered.push_back(w);
            idfMap[w] = v;
        }
        dictPos.clear();
        for (size_t i=0;i<ordered.size();++i) dictPos[ordered[i]] = (int)i;
        rbtree_search_->setDictionary(dictPos);
        rbtree_search_->setIDFValues(idfMap);
        rbtree_search_->setKeywordNum((int)ordered.size());
        vector<bool> svec;
        if (array_s_override && array_s_override->size() == ordered.size()) {
            svec.reserve(array_s_override->size());
            for (uint8_t v : *array_s_override) {
                svec.push_back(v != 0);
            }
        } else {
            svec.resize(ordered.size());
            std::random_device rd;
            std::mt19937 rng(rd());
            std::uniform_int_distribution<int> dist(0, 1);
            for (size_t i = 0; i < ordered.size(); ++i) {
                svec[i] = dist(rng) != 0;
            }
        }
        rbtree_search_->setArrayS(svec);

        std::string path = datasetRoot() + "/keys/allWordsIDF.txt";
        std::ofstream out(path, std::ios::binary);
        if (out.is_open()) { out.write(file_content.c_str(), file_content.size()); out.close(); }
        std::string s_path = datasetRoot() + "/keys/array_s.bin";
        std::ofstream s_out(s_path, std::ios::binary);
        if (s_out.is_open()) {
            for (bool b : svec) {
                uint8_t v = b ? 1 : 0;
                s_out.write(reinterpret_cast<const char*>(&v), 1);
            }
            s_out.close();
        }
        return true;
    } catch (const std::exception& e) {
        cerr << "applyDictIdf error: " << e.what() << endl; return false;
    }
}

bool StorageService::ensureDictIdfLoadedFromDisk() {
    try {
        if (!rbtree_search_) rbtree_search_ = make_unique<RBTreeSearch>();
        if (!rbtree_search_->getDictionary().empty() && rbtree_search_->getKeywordNum() > 0) {
            return true;
        }
        std::string path = datasetRoot() + "/keys/allWordsIDF.txt";
        if (!filesystem::exists(path)) return false;
        std::ifstream in(path, std::ios::binary);
        if (!in.is_open()) return false;
        std::stringstream buffer; buffer << in.rdbuf(); in.close();
        std::string content = buffer.str();
        std::vector<uint8_t> array_s_bytes;
        std::string s_path = datasetRoot() + "/keys/array_s.bin";
        if (filesystem::exists(s_path)) {
            std::ifstream s_in(s_path, std::ios::binary);
            if (s_in.is_open()) {
                uint8_t v;
                while (s_in.read(reinterpret_cast<char*>(&v), 1)) {
                    array_s_bytes.push_back(v ? 1 : 0);
                }
                s_in.close();
            }
        }
        const std::vector<uint8_t>* ptr = array_s_bytes.empty() ? nullptr : &array_s_bytes;
        return applyDictIdf(content, ptr);
    } catch (const std::exception& e) {
        cerr << "ensureDictIdfLoadedFromDisk error: " << e.what() << endl; return false;
    }
}

vector<string> StorageService::getDictionaryVector() const {
    vector<string> dict;
    if (rbtree_search_) {
        auto m = rbtree_search_->getDictionary();
        vector<pair<string,int>> tmp(m.begin(), m.end());
        sort(tmp.begin(), tmp.end(), [](const auto& a, const auto& b){ return a.second < b.second; });
        dict.reserve(tmp.size());
        for (const auto& kv : tmp) dict.push_back(kv.first);
    }
    return dict;
}

vector<double> StorageService::getIDFVectorAligned() const {
    vector<double> idf;
    if (rbtree_search_) {
        auto dict = rbtree_search_->getDictionary();
        auto idfm = rbtree_search_->getIDFValues();
        idf.resize(dict.size(), 0.0);
        for (const auto& kv : dict) {
            auto it = idfm.find(kv.first);
            if (it != idfm.end()) idf[kv.second] = it->second;
        }
    }
    return idf;
}

int StorageService::getKeywordDim() const {
    return rbtree_search_ ? rbtree_search_->getKeywordNum() : 0;
}

std::vector<int> StorageService::getArraySVector() const {
    std::vector<int> arr;
    if (rbtree_search_) {
        auto as = rbtree_search_->getArrayS();
        arr.reserve(as.size());
        for (bool b : as) arr.push_back(b ? 1 : 0);
    }
    return arr;
}




