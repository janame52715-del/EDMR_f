#pragma once

#include <vector>
#include <string>
#include <map>
#include <queue>
#include <cmath>
#include "RBTreeNode.h"

using namespace std;

struct cmp
{
    bool operator()(RBTreeNode* a, RBTreeNode* b)
    {
        return a->score > b->score; // 降序排列
    }
};

class RBTreeSearch
{
public:
    RBTreeSearch(void);
    ~RBTreeSearch(void);
    
    // 主要功能函数
    void GetAllKeywords(vector<string> strPaths);  // 改为string参数
    void GetAllFilesInFolder(string path, vector<string> &strPaths);  // 改为string参数
    bool ConstructRBTree(string path, string &keywordNum, string &docNum, string &contime);  // 改为string参数
    void SearchRBTree(RBTreeNode* node);
    void Updata_Top_K_List(RBTreeNode* node);
    void startSearch(vector<string> keywords_list, string &time, vector<string> &result_list, int k, string &w_time);  // 改为string参数
    // 使用已生成的陷门/加密查询向量进行检索（trapdoor 维度应为 2*KEYWORD_NUM）
    void startSearchWithTrapdoor(const vector<double>& trapdoor, string &time, vector<string> &result_list, int k);
    
    // 加密相关函数
    void GenEncryptedQuery(vector<vector<double>> Matrix1_inv, vector<vector<double>> Matrix2_inv);
    void GenRand(cv::Mat* arr, int seed);
    void MatrixToVector(cv::Mat* M, vector<vector<double>> &Matrix);
    void GenEncTree_dataSplit(RBTreeNode* node);
    // 只测加密拆分耗时：对整棵树执行与 enc_dataSplit 等价的计算，但不改写节点数据
    long long measureEncTreeSplitMsEphemeral();
    
    // 获取全局变量（用于组件间通信）
    map<string, int> getDictionary() const { return Dictionary; }
    map<string, double> getIDFValues() const { return IDFVALUE; }
    RBTreeNode* getRBTreeRoot() const { return RBTreeRoot; }
    vector<bool> getArrayS() const { return ARRAY_S; }
    int getKeywordNum() const { return KEYWORD_NUM; }
    
    // 设置全局变量（用于组件间通信）
    void setDictionary(const map<string, int>& dict) { Dictionary = dict; }
    void setIDFValues(const map<string, double>& idf) { IDFVALUE = idf; }
    void setRBTreeRoot(RBTreeNode* root) { RBTreeRoot = root; }
    void setArrayS(const vector<bool>& array_s) { ARRAY_S = array_s; }
    void setKeywordNum(int num) { KEYWORD_NUM = num; }

private:
    // 全局变量（原项目中的全局变量，现在作为类成员）
    map<string, int> Dictionary; // 词汇的字典位置映射
    map<string, double> IDFVALUE; // 词汇的逆文档频率（IDF）
    RBTreeNode* RBTreeRoot; // 红黑树根节点
    RBTreeNode* RBTreeRoot_Enc;
    double K_TH_SCORE;
    int KEYWORD_NUM; // 关键字维度数
    int num_k;    // the value of k
    vector<double> queryVector;
    
    priority_queue<RBTreeNode*, vector<RBTreeNode*>, cmp> Top_K_Queue; // 存储前 K 个匹配项
    priority_queue<RBTreeNode*, vector<RBTreeNode*>, cmp> Whole_Queue; // queue without cutting
    vector<bool> ARRAY_S; // 搜索时的随机数组
    
    // 内部辅助函数
    bool loadIDFFromFile(const string& filePath);
    vector<string> splitString(const string& str, char delimiter);
    string formatDouble(double value, int precision = 6);

};


