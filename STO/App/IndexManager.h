#ifndef INDEX_MANAGER_H
#define INDEX_MANAGER_H

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <mutex>

class RBTreeNode;
class RBTreeSearch;

class IndexManager {
public:
    IndexManager();
    ~IndexManager();

    bool createIndex(const std::string& dataset_path);
    bool loadIndex(const std::string& index_path);
    bool saveIndex(const std::string& index_path);
    bool deleteIndex(const std::string& index_path);
    
    bool isIndexLoaded() const;
    std::string getIndexInfo() const;
    std::map<std::string, std::string> getIndexStatistics() const;
    
    std::vector<std::string> search(const std::vector<double>& query_vector, int top_k);
    std::vector<std::string> searchByKeywords(const std::vector<std::string>& keywords, int top_k);
    
    bool rebuildIndex(const std::string& dataset_path);
    bool updateIndex(const std::string& new_documents_path);
    bool optimizeIndex();
    
    void setIndexMetadata(const std::string& key, const std::string& value);
    std::string getIndexMetadata(const std::string& key) const;
    
    RBTreeSearch* getRBTreeSearch() const { return rbtree_search_.get(); }
    RBTreeNode* getRoot() const { return root_; }

private:
    std::unique_ptr<RBTreeSearch> rbtree_search_;
    RBTreeNode* root_;
    std::string index_path_;
    std::map<std::string, std::string> metadata_;
    mutable std::mutex index_mutex_;
    bool is_loaded_;
    
    bool validateDataset(const std::string& dataset_path);
    bool validateIndex(const std::string& index_path);
    std::string generateIndexId();
    bool createIndexBackup(const std::string& index_path);
    bool restoreIndexBackup(const std::string& backup_path);
    
    std::string serializeIndex() const;
    bool deserializeIndex(const std::string& data);
    
    bool compactIndex();
    bool defragmentIndex();
};

#endif // INDEX_MANAGER_H
