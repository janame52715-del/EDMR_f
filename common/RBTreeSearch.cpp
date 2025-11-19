#include "RBTreeSearch.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <filesystem>
#include <ctime>
#include <opencv2/opencv.hpp>
#include <cmath>
#include <unordered_set>

using namespace std;

RBTreeSearch::RBTreeSearch()
{
    RBTreeRoot = nullptr;
    RBTreeRoot_Enc = nullptr;
    K_TH_SCORE = 0.0;
    KEYWORD_NUM = 0;
    num_k = 0;
}

RBTreeSearch::~RBTreeSearch()
{
    if (RBTreeRoot) {
        delete RBTreeRoot;
        RBTreeRoot = nullptr;
    }
}

// 从所有文件中提取关键字集合，生成关键字字典 Dictionary
void RBTreeSearch::GetAllKeywords(vector<string> strPaths)
{
    // 注意：不再清空 Dictionary，保留从 allWordsIDF.txt 加载的词典
    // Dictionary.clear();
    int wordIndex = Dictionary.size(); // 从现有词典大小开始编号
    for (size_t fi = 0; fi < strPaths.size(); fi++)
    {
        ifstream file(strPaths[fi]);
        string line;
        
        while (getline(file, line))
        {
            size_t pos = line.find(' '); // 定位分隔符
            if (pos != string::npos)
            {
                // 定位成功
                string keyword = line.substr(0, pos); // 前面的字符串为新的分隔单元
                if (Dictionary.find(keyword) == Dictionary.end())
                {
                    Dictionary[keyword] = wordIndex;
                    wordIndex++;
                }
            }		
        }
        file.close();
    }
}

// 从指定文件夹中读取所有 .txt 文件，返回路径
void RBTreeSearch::GetAllFilesInFolder(string path, vector<string> &strPaths)
{
    try {
        for (const auto & entry : filesystem::directory_iterator(path))
        {
            if (entry.is_regular_file())
            {
                string filename = entry.path().string();
                string extension = entry.path().extension().string();
                
                // 转换为小写进行比较
                transform(extension.begin(), extension.end(), extension.begin(), ::tolower);
                
                if (extension == ".txt")
                {
                    strPaths.push_back(filename);
                }
            }
        }
    } catch (const filesystem::filesystem_error& ex) {
        cerr << "Error reading directory: " << ex.what() << endl;
    }
}

// 构建红黑树索引结构，主要步骤：
// 1. 调用 GetAllFilesInFolder 和 GetAllKeywords
// 2. 统计关键字数量
// 3. 为每个文件提取关键字 + 权值，构建一个向量，作为叶节点 RBTreeNode
// 4. 自底向上合并叶节点，构建红黑树
// 5. 调用 GenEncTree_dataSplit() 对每个节点进行加密
// 6. 计时并返回结果
bool RBTreeSearch::ConstructRBTree(string path, string &keywordNum, string &docNum, string &contime)
{
    // 若已存在上一轮构建的树，先释放，避免多次构建导致的内存占用累积（OOM -> Killed）
    if (RBTreeRoot) {
        try { delete RBTreeRoot; } catch(...) {}
        RBTreeRoot = nullptr;
    }
    if (RBTreeRoot_Enc) {
        try { delete RBTreeRoot_Enc; } catch(...) {}
        RBTreeRoot_Enc = nullptr;
    }

    vector<RBTreeNode*> tempNodes;
    vector<string> strPaths;
    GetAllFilesInFolder(path, strPaths); // 获取文件列表，包含所有文件
    
    // 如果词典已经通过 allWordsIDF.txt 加载，则不再重新构建词典
    if (Dictionary.empty()) {
        std::cerr << "[RBTreeSearch] Dictionary is empty, building from documents..." << std::endl;
    GetAllKeywords(strPaths); // 统计文件对应的关键字集
    } else {
        std::cerr << "[RBTreeSearch] Using pre-loaded dictionary (" << Dictionary.size() 
                  << " terms), skipping GetAllKeywords." << std::endl;
    }

    docNum = to_string(strPaths.size());

    if (Dictionary.size() == 0)
    {
        cerr << "Caution: Dictionary is empty!" << endl;
        return false;
    }
    KEYWORD_NUM = Dictionary.size() + KEY_EXTEND;
    keywordNum = to_string(KEYWORD_NUM);

    // 若未加载过 IDF，则为所有词赋默认权重 1.0，避免后续查询依赖外部文件
    if (IDFVALUE.empty()) {
        for (const auto& kv : Dictionary) {
            IDFVALUE[kv.first] = 1.0;
        }
    }

    // 开始计时
    auto start_time = chrono::high_resolution_clock::now();

    // 为每个文件创建叶节点，并统计每个词的文档频率（DF）
    map<string,int> docFreq;
    for (size_t fi = 0; fi < strPaths.size(); fi++)   
    {   
        string leafname = strPaths[fi];
        vector<double> vecData(KEYWORD_NUM, 0); // 初始化文件向量，所有维度值初始化为0
        // 本文档中出现过的词，用于 DF 统计
        std::unordered_set<string> termsInDoc;
        // 读取文件的关键字及权值
        ifstream file(strPaths[fi]);
        string line;
        while (getline(file, line))
        {
            size_t pos = line.find(' '); // 定位分隔符
            if (pos != string::npos)
            {
                // 定位成功
                string keyword = line.substr(0, pos); // 前面的字符串为新的分隔单元
                string weightStr = line.substr(pos + 1);
                double weight = stod(weightStr);	
                
                if (Dictionary.find(keyword) != Dictionary.end())
                {
                    vecData[Dictionary[keyword]] = weight;
                    if (weight != 0.0) {
                        termsInDoc.insert(keyword);
                    }
                }
                else
                {
                    // 词不在字典中：跳过而不是失败，保证构建在字典不完全时也能继续
                    continue;
                }	
            }
        }
        file.close();

        // 更新 DF
        for (const auto& t : termsInDoc) {
            docFreq[t]++;
        }
        
        // 注意：为与 OneRun_SGX_RBTreeSearch 对齐，文档向量不做 L2 归一化。
        
        // 创建文件对应的叶节点
        RBTreeNode *leafNode = new RBTreeNode;
        leafNode->InitialLeaf(vecData, leafname);
        tempNodes.push_back(leafNode); 
    }

    // 自底向上构建红黑树
    vector<RBTreeNode*> sec_tempnodes;
    while (tempNodes.size() > 0)
    {
        if (tempNodes.size() % 2 == 0)
        {
            for (size_t i = 0; i < tempNodes.size(); i += 2)
            {
                RBTreeNode* interNode = new RBTreeNode;
                RBTreeNode* leftNode = tempNodes[i];
                RBTreeNode* rightNode = tempNodes[i + 1];

                interNode->InitialInternalNode(leftNode, rightNode);
                leftNode->parent = interNode;
                rightNode->parent = interNode;
                sec_tempnodes.push_back(interNode);
            }
            tempNodes.clear();
            tempNodes = sec_tempnodes;
            sec_tempnodes.clear();
            if (tempNodes.size() == 1)
            {
                RBTreeRoot = tempNodes[0];
                break;
            }
        }
        else
        {
            if (tempNodes.size() > 4)
            {
                for (size_t n = 0; n < tempNodes.size() - 1; n += 2)
                {
                    RBTreeNode* interNode = new RBTreeNode;
                    RBTreeNode* leftNode = tempNodes[n];
                    RBTreeNode* rightNode = tempNodes[n + 1];
                    
                    interNode->InitialInternalNode(leftNode, rightNode);
                    leftNode->parent = interNode;
                    rightNode->parent = interNode;
                    sec_tempnodes.push_back(interNode);
                }
                RBTreeNode* sec_lastNode = sec_tempnodes[sec_tempnodes.size() - 1];
                RBTreeNode* lastNode = tempNodes[tempNodes.size() - 1];
                RBTreeNode* last_merge = new RBTreeNode;
                last_merge->InitialInternalNode(sec_lastNode, lastNode);
                sec_lastNode->parent = last_merge;
                lastNode->parent = last_merge;
                sec_tempnodes.pop_back();
                sec_tempnodes.push_back(last_merge);
                tempNodes.clear();
                tempNodes = sec_tempnodes;
                sec_tempnodes.clear();
            }
            else if (tempNodes.size() == 3)
            {
                RBTreeNode* firstNode = tempNodes[0];
                RBTreeNode* secNode = tempNodes[1];
                RBTreeNode* thirdNode = tempNodes[2];
                RBTreeNode* tempNode = new RBTreeNode;
                RBTreeNode* finalNode = new RBTreeNode;
                tempNode->InitialInternalNode(firstNode, secNode);
                firstNode->parent = tempNode;
                secNode->parent = tempNode;
                finalNode->InitialInternalNode(tempNode, thirdNode);
                tempNode->parent = finalNode;
                thirdNode->parent = finalNode;
                RBTreeRoot = finalNode;
                break;
            }					
        }
    }

    // 生成随机数组ARRAY_S（保留用于后续加密检索），暂不执行加密拆分以避免内存占用
    // 注意：若需要加密检索功能，需在 SEA 调用前执行 GenEncTree_dataSplit(RBTreeRoot);
    if (ARRAY_S.size() != static_cast<size_t>(KEYWORD_NUM)) {
    ARRAY_S.clear();
    srand(static_cast<unsigned int>(::time(nullptr)));
    for (int i = 0; i < KEYWORD_NUM; i++)
    {
        ARRAY_S.push_back(rand() % 2);
    }
    }
    // GenEncTree_dataSplit(RBTreeRoot); // 暂注释掉，避免 2*KEYWORD_NUM 维度导致内存不足

    // 计算构建时间
    auto end_time = chrono::high_resolution_clock::now();
    auto duration = chrono::duration_cast<chrono::milliseconds>(end_time - start_time);
    contime = to_string(duration.count());

    // 如果 IDF 已经通过 allWordsIDF.txt 加载，则不再重新计算 IDF
    // 只有在 IDFVALUE 为空时才基于 DF 计算 IDF
    if (IDFVALUE.empty() || IDFVALUE.size() < Dictionary.size()) {
        std::cerr << "[RBTreeSearch] Recalculating IDF from document frequencies..." << std::endl;
        // IDFVALUE.clear(); // 不清空，保留已加载的 IDF
    int N = static_cast<int>(strPaths.size());
    for (const auto& kv : Dictionary) {
        const string& word = kv.first;
            // 只计算尚未有 IDF 值的词
            if (IDFVALUE.find(word) == IDFVALUE.end()) {
        int df = (docFreq.find(word) != docFreq.end()) ? docFreq[word] : 0;
        double idf = (df > 0) ? std::log(static_cast<double>(N) / static_cast<double>(df)) : 0.0;
        IDFVALUE[word] = idf;
            }
        }
    } else {
        std::cerr << "[RBTreeSearch] Using pre-loaded IDF (" << IDFVALUE.size() 
                  << " terms), skipping IDF recalculation." << std::endl;
    }

    return true;
}

void RBTreeSearch::GenEncTree_dataSplit(RBTreeNode* node)
{
    if (node)
    {
        node->enc_dataSplit(ARRAY_S);
        GenEncTree_dataSplit(node->leftChild);
        GenEncTree_dataSplit(node->rightChild);
    }
    return;
}

// 仅测时版：执行与 enc_dataSplit 类似的计算，但不写回节点，避免内存激增导致进程被杀
long long RBTreeSearch::measureEncTreeSplitMsEphemeral()
{
    auto enc_t0 = chrono::steady_clock::now();
    // 统一 RNG，避免每节点重复播种导致开销偏大
    cv::RNG rng((unsigned)::time(nullptr));
    std::function<void(RBTreeNode*)> dfs = [&](RBTreeNode* n){
        if (!n) return;
        // 局部计算，不更改 n->m_Data
        const vector<double>& src = n->m_Data;
        vector<double> m1_Data = src;
        vector<double> m2_Data = src;
        int dimen = (int)ARRAY_S.size();
        int limit = (int)std::min<size_t>(src.size(), (size_t)dimen);
        for (int i = 0; i < limit; ++i) {
            if (!ARRAY_S[i]) {
                double ran = rng.uniform(0.0, 1.0);
                m1_Data[i] = ran;
                m2_Data[i] = m2_Data[i] - ran;
            }
        }
        // 模拟拼接，但不写回节点
        m1_Data.reserve(m1_Data.size() + (size_t)limit);
        for (int i = 0; i < limit; ++i) {
            m1_Data.push_back(m2_Data[i]);
        }
        dfs(n->leftChild);
        dfs(n->rightChild);
    };
    dfs(RBTreeRoot);
    auto enc_t1 = chrono::steady_clock::now();
    return (long long)chrono::duration_cast<chrono::milliseconds>(enc_t1 - enc_t0).count();
}

// 执行搜索功能
// 1. 从 allWordsIDF.txt 读取关键字 IDF 值
// 2. 构建查询向量
// 3. 对查询向量进行加密（对应数据加密的输入）
// 4. 调用各节点的得分计算
// 5. 递归搜索红黑树
// 6. 维护一个大小为 k 的最小堆
// 7. 返回前 k 个匹配文件及得分
void RBTreeSearch::startSearch(vector<string> keywords_list, string &time, vector<string> &result_list, int k, string &w_time)
{
    // 使用内存中的 IDFVALUE（构建阶段已填充）。若依然为空，则为输入关键词赋默认权重 1.0
    
    num_k = k;

    // 开始构建查询向量和top-k队列
    auto start_time = chrono::high_resolution_clock::now();

    queryVector.clear();
    queryVector.resize(KEYWORD_NUM, 0);

    vector<int> loc;
    double sum = 0;
    for (size_t n = 0; n < keywords_list.size(); n++)
    {
        const auto dictIt = Dictionary.find(keywords_list[n]);
        if (dictIt != Dictionary.end())
        {
            const auto idfIt = IDFVALUE.find(keywords_list[n]);
            const double idf = (idfIt != IDFVALUE.end()) ? idfIt->second : 1.0;
            loc.push_back(dictIt->second);
            sum += double(idf * idf);
            queryVector[dictIt->second] = idf;
        }
        else
        {
            cerr << "Caution: Keyword is not in dictionary!" << endl;
            continue;
        }	
    }
    if (loc.size() == 0)
    {
        cerr << "Caution: No Keyword you have input is in dictionary!" << endl;
        return;
    }
    for (size_t c = 0; c < loc.size(); c++)
    {
        queryVector[loc[c]] /= sqrt(abs(sum));
    }

    // 暂不使用加密拆分，保持 queryVector 为 KEYWORD_NUM 维度（与文档向量一致）
    // queryVector 扩维逻辑已移除，直接使用归一化的查询向量进行点积

    auto end_time = chrono::high_resolution_clock::now();
    auto duration = chrono::duration_cast<chrono::milliseconds>(end_time - start_time);
    w_time = to_string(duration.count());

    while (!Top_K_Queue.empty())
    {
        Top_K_Queue.pop();
    }
    
    K_TH_SCORE = 0;
    // 正式开始搜索
    start_time = chrono::high_resolution_clock::now();

    RBTreeRoot->node_scoreCal(queryVector);
    SearchRBTree(RBTreeRoot); // search function

    end_time = chrono::high_resolution_clock::now();
    duration = chrono::duration_cast<chrono::milliseconds>(end_time - start_time);
    time = to_string(duration.count());

    // 整理结果
    priority_queue<RBTreeNode*, vector<RBTreeNode*>, cmp> temp = Top_K_Queue;
    vector<string> listResult;
    while (!temp.empty())
    {
        RBTreeNode* node = temp.top();
        std::cerr << "[RBTreeSearch] candidate " << node->fileName << " score=" << node->score << std::endl;
        string filename = node->fileName;
        string score = formatDouble(node->score);
        listResult.push_back(filename);
        listResult.push_back(score);
        temp.pop();
    }

    result_list.clear();
    for (int i = listResult.size() - 1; i >= 0; i -= 2)
    {
        result_list.push_back(listResult[i - 1]);
        result_list.push_back(listResult[i]);
    }
}

// 递归地搜索红黑树，根据分支剪枝，只进入到可能产生更高得分的分支
void RBTreeSearch::SearchRBTree(RBTreeNode* node)
{
    if (!node->tag)
    {
        RBTreeNode *leftNode = node->leftChild;
        RBTreeNode *rightNode = node->rightChild;

        if (node->score > K_TH_SCORE)
        {
            leftNode->node_scoreCal(queryVector);
            rightNode->node_scoreCal(queryVector);
            if (leftNode->score >= rightNode->score)
            {
                SearchRBTree(node->leftChild);
                SearchRBTree(node->rightChild);
            }
            else 
            {
                SearchRBTree(node->rightChild);
                SearchRBTree(node->leftChild);
            }
        }
        return;
    }
    else
    {
        if (node->score > 0)
        {
            Updata_Top_K_List(node);
        }		
        return;
    }
}

// 维护 Top-K 队列逻辑
void RBTreeSearch::Updata_Top_K_List(RBTreeNode* node)
{
    if (Top_K_Queue.size() < static_cast<size_t>(num_k - 1))
    {
        Top_K_Queue.push(node);	
        K_TH_SCORE = 0;
    }
    else if (Top_K_Queue.size() == static_cast<size_t>(num_k - 1))
    {
        Top_K_Queue.push(node);
        RBTreeNode* least_node = Top_K_Queue.top();
        K_TH_SCORE = least_node->score;		
    }
    else if (Top_K_Queue.size() == static_cast<size_t>(num_k))
    {
        RBTreeNode* least_node = Top_K_Queue.top();
        if (node->score > least_node->score)
        {
            Top_K_Queue.pop();
            Top_K_Queue.push(node);
            RBTreeNode* new_least = Top_K_Queue.top();
            K_TH_SCORE = new_least->score;
        }	
    }
}

// 使用已生成陷门（加密查询向量）进行检索
void RBTreeSearch::startSearchWithTrapdoor(const vector<double>& trapdoor, string &time, vector<string> &result_list, int k)
{
    // 检查索引是否已构建
    if (!RBTreeRoot) {
        std::cerr << "[RBTreeSearch] ERROR: RBTreeRoot is NULL, cannot perform search!" << std::endl;
        time = "0";
        result_list.clear();
        return;
    }
    
    if (Dictionary.empty()) {
        std::cerr << "[RBTreeSearch] ERROR: Dictionary is empty, cannot perform search!" << std::endl;
        time = "0";
        result_list.clear();
        return;
    }
    
    num_k = k;

    // 直接使用传入的 trapdoor 作为查询向量
    queryVector = trapdoor;

    while (!Top_K_Queue.empty()) Top_K_Queue.pop();
    K_TH_SCORE = 0;

    auto start_time = chrono::high_resolution_clock::now();
    RBTreeRoot->node_scoreCal(queryVector);
    SearchRBTree(RBTreeRoot);
    auto end_time = chrono::high_resolution_clock::now();
    auto duration = chrono::duration_cast<chrono::milliseconds>(end_time - start_time);
    time = to_string(duration.count());

    priority_queue<RBTreeNode*, vector<RBTreeNode*>, cmp> temp = Top_K_Queue;
    vector<string> listResult;
    while (!temp.empty())
    {
        RBTreeNode* node = temp.top();
        string filename = node->fileName;
        string score = formatDouble(node->score);
        listResult.push_back(filename);
        listResult.push_back(score);
        temp.pop();
    }
    result_list.clear();
    for (int i = listResult.size() - 1; i >= 0; i -= 2)
    {
        result_list.push_back(listResult[i - 1]);
        result_list.push_back(listResult[i]);
    }
}

void RBTreeSearch::GenRand(cv::Mat* arr, int seed)
{
    // 创建随机数生成器
    cv::RNG rng(seed);

    // 生成均匀分布的随机数
    rng.fill(*arr, cv::RNG::UNIFORM, 0.0, 1.0);
}

void RBTreeSearch::MatrixToVector(cv::Mat* M, vector<vector<double>> &Matrix)
{
    double *data = (double *)(M->data);
    for (int i = 0; i < M->rows; i++)
    {
        vector<double> temp;
        for (int j = 0; j < M->cols; j++)
        {
            temp.push_back(data[i * M->cols + j]);
        }
        Matrix.push_back(temp);
    }
}

// 辅助函数实现
bool RBTreeSearch::loadIDFFromFile(const string& filePath)
{
    ifstream file(filePath);
    if (!file.is_open()) {
        return false;
    }
    
    string line;
    while (getline(file, line))
    {
        size_t pos = line.find(' ');
        if (pos != string::npos)
        {
            string keyword = line.substr(0, pos);
            string weightStr = line.substr(pos + 1);
            double weight = stod(weightStr);
            IDFVALUE[keyword] = weight;
        }		
    }
    file.close();
    return true;
}

vector<string> RBTreeSearch::splitString(const string& str, char delimiter)
{
    vector<string> tokens;
    stringstream ss(str);
    string token;
    while (getline(ss, token, delimiter)) {
        tokens.push_back(token);
    }
    return tokens;
}

string RBTreeSearch::formatDouble(double value, int precision)
{
    stringstream ss;
    ss.precision(precision);
    ss << fixed << value;
    return ss.str();
}


