#ifndef _RBTREESEARCH_SGX_H_
#define _RBTREESEARCH_SGX_H_

// SGX兼容的RBTreeSearch接口
// 这个文件提供了与原始RBTreeSearch相同的接口，但适配SGX环境

#include <vector>
#include <map>
#include <algorithm>
#include <string>

class RBTreeSearch {
public:
    RBTreeSearch();
    ~RBTreeSearch();
    
    // 保持与原始接口完全一致
    bool initialize(const std::vector<std::string>& dictionary,
                   const std::vector<double>& idf_values);
    
    std::vector<std::string> search(const std::vector<double>& trapdoor, int top_k);
    
    std::map<std::string, std::string> getStatistics() const;

private:
    // 内部实现细节
    std::vector<std::string> m_dictionary;
    std::vector<double> m_idf_values;
    std::map<std::string, std::string> m_statistics;
};

#endif

