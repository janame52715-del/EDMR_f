#ifndef STORAGE_SERVICE_H
#define STORAGE_SERVICE_H

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <thread>
#include <atomic>

// Forward declarations from original project
class RBTreeNode;
class RBTreeSearch;

class StorageService {
public:
    StorageService();
    ~StorageService();

    // Initialize the storage service
    bool initialize(const std::string& storage_path, int port, int max_connections);
    
    // Start the service
    void start();
    
    // Stop the service
    void stop();
    
    // Check if service is running
    bool isRunning() const;

    // Storage operations
    bool storeIndex(const std::string& index_data);
    bool storeDocument(const std::string& doc_id, const std::string& encrypted_data);
    std::string retrieveDocument(const std::string& doc_id);
    // Apply dictionary/IDF from allWordsIDF.txt content
    bool applyDictIdf(const std::string& file_content, const std::vector<uint8_t>* array_s_override = nullptr);
    
    // Index operations
    bool buildIndex(const std::string& dataset_path);
    bool buildIndexFromUploads();
    // 新增：限制文档数量的索引构建（用于内存受限场景）
    bool buildIndexFromUploads(int max_docs);
    std::vector<std::string> searchIndex(const std::vector<double>& query_vector, int top_k);
    std::vector<std::string> searchByKeywords(const std::vector<std::string>& keywords, int top_k);
    std::vector<std::string> searchEncrypted(const std::vector<double>& trapdoor, int top_k);

    // Dictionary/IDF accessors (for SEA initialization)
    std::vector<std::string> getDictionaryVector() const;
    std::vector<double> getIDFVectorAligned() const;
    int getKeywordDim() const;
    std::vector<int> getArraySVector() const;
    // Ensure dictionary/IDF are loaded from datasets/<id>/dict/allWordsIDF.txt if memory is empty
    bool ensureDictIdfLoadedFromDisk();
    
    // Statistics
    std::map<std::string, std::string> getStatistics() const;
    // 最近一次“加密树”耗时（ms）
    long long getLastEncMsTree() const { return last_enc_ms_tree_; }
    // 最近一次文档数（用于估算加密树节点数）
    int getLastDocCount() const { return last_doc_count_; }
    // 真实生成并落盘加密索引树（流式写入 datasets/<id>/index_enc/tree.dat）
    bool writeEncryptedIndexToDisk();

    // Dataset switching
    void setActiveDataset(const std::string& dataset_id);
    std::string getActiveDataset() const { return active_dataset_id_; }

private:
    std::string storage_path_;
    int port_;
    int max_connections_;
    std::atomic<bool> is_running_;
    // 当前活动数据集ID（空为默认）
    std::string active_dataset_id_;
    
    // Original project components
    std::unique_ptr<RBTreeSearch> rbtree_search_;
    RBTreeNode* rbtree_root_;
    int last_doc_count_ = 0;
    long long last_build_ms_ = 0;
    long long last_enc_ms_tree_ = 0;
    bool linear_mode_ = false; // 构建失败时启用的线性检索模式（无内存索引）
    
    // Thread for service
    std::thread service_thread_;
    
    // Internal methods
    void runService();
    bool loadExistingIndex();
    bool saveIndex();
    void cleanup();
    std::string serializeIndex();
    std::string getDocumentsDir() const;
    // Dataset helpers
    std::string datasetRoot() const;
    bool ensureDatasetDirectories();
    
    // File operations
    bool createStorageDirectory();
    std::string getIndexFilePath() const;
    std::string getDocumentFilePath(const std::string& doc_id) const;

    // 线性检索（回退）
    std::vector<std::string> searchByKeywordsLinear(const std::vector<std::string>& keywords, int top_k);
};

#endif // STORAGE_SERVICE_H



