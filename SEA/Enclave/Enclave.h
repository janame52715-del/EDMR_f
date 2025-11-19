#ifndef _ENCLAVE_H_
#define _ENCLAVE_H_

#include <stdint.h>
#include <vector>
#include <string>
#include <map>
#include <memory>
#include <mutex>
#include <chrono>
#include "RBTreeSearch_sgx.h"

// 陷门生成器类
class TrapdoorGenerator {
public:
    TrapdoorGenerator();
    ~TrapdoorGenerator();

    bool initialize(const std::vector<std::string>& dictionary,
                   const std::vector<double>& idf_values);
    
    std::vector<double> generateTrapdoor(const std::vector<double>& query_vector);
    
    std::map<std::string, std::string> getStatistics() const;

    // 新增：供执行器初始化使用的只读访问接口
    std::vector<std::string> getDictionary() const;
    std::vector<double> getIdfValues() const;

private:
    void generateRandomArrayS();
    void generateRandomMatrices();
    void updateStatistics(const std::string& key, const std::string& value);

    std::vector<std::string> m_dictionary;
    std::vector<double> m_idf_values;
    std::vector<bool> m_array_s;
    std::vector<std::vector<double>> m_matrix1_inv;
    std::vector<std::vector<double>> m_matrix2_inv;
    std::map<std::string, std::string> m_statistics;
    mutable std::mutex m_mutex;
};

// 加密搜索执行器类
class EncryptedSearchExecutor {
public:
    EncryptedSearchExecutor();
    ~EncryptedSearchExecutor();

    // 修改：与实现保持一致，接受字典与IDF
    bool initialize(const std::vector<std::string>& dictionary,
                    const std::vector<double>& idf_values);
    std::vector<std::string> executeSearch(const std::vector<double>& trapdoor, int top_k);
    std::map<std::string, std::string> getStatistics() const;

private:
    void updateStatistics(const std::string& key, const std::string& value);
    std::vector<std::string> parseSearchResults(const std::string& results);

    std::unique_ptr<RBTreeSearch> m_search_engine;
    std::map<std::string, std::string> m_statistics;
    mutable std::mutex m_mutex;
};

// RBTreeSearch现在通过RBTreeSearch_sgx.h包含

// 辅助函数
void print_string(const char* str);
uint64_t get_time();
void log_error(const char* error);

#endif


