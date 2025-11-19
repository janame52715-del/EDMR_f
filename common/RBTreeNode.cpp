#include "RBTreeNode.h"
#include <vector>
#include <cstdlib>
#include <ctime>
#include <opencv2/opencv.hpp>

using namespace std;

// 红黑树节点实现，管理每个节点的结构和数据操作
RBTreeNode::RBTreeNode()
{
    leftChild = nullptr;
    rightChild = nullptr;
    parent = nullptr;
    score = 0.0;
    tag = false;
}

RBTreeNode::~RBTreeNode()
{
    // 清理子节点
    if (leftChild) {
        delete leftChild;
        leftChild = nullptr;
    }
    if (rightChild) {
        delete rightChild;
        rightChild = nullptr;
    }
}

// 为叶节点初始化数据，包含文件向量
void RBTreeNode::InitialLeaf(vector<double> vectorData, string fileNumber)
{
    m_Data = vectorData; // 节点存储的向量数据
    int vecSize = vectorData.size();
    srand(::time(nullptr));  // 使用Linux兼容的时间函数
    int r = 0;
    while (r < (KEY_EXTEND > 0 ? KEY_EXTEND / 2 : 0))
    {
        int loc = (KEY_EXTEND > 0) ? (int)(rand() % KEY_EXTEND) + vecSize - KEY_EXTEND : vecSize - 1;
        if (m_Data[loc] != 1)
        {
            m_Data[loc] = 1;
            r++;
        }		
    }

    leftChild = nullptr; // 树结构指针
    rightChild = nullptr; // 树结构指针 
    parent = nullptr; // 树结构指针
    fileName = fileNumber; // 文件名，叶节点有效
    score = 0; // 节点得分
    tag = true; // 是否为叶节点
}

// 将子节点合并为内部节点，内部节点数据取子节点数据的最大值
void RBTreeNode::InitialInternalNode(RBTreeNode *left, RBTreeNode *right)
{
    m_Data = left->m_Data;
    int vecSize = m_Data.size();
    vector<double> rightWeight = right->m_Data;	
    for (int ki = 0; ki < vecSize; ki++)
    {
        if (m_Data[ki] < rightWeight[ki])
            m_Data[ki] = rightWeight[ki];	
    }

    leftChild = left;
    rightChild = right;
    parent = nullptr;

    fileName = "";
    score = 0;
    tag = false;
}

// 计算节点得分，点积
void RBTreeNode::node_scoreCal(vector<double> queryVector)
{
    double temp = 0;
    if (!queryVector.empty() && !m_Data.empty())
    {
        size_t n = queryVector.size() < m_Data.size() ? queryVector.size() : m_Data.size();
        for (size_t ki = 0; ki < n; ki++)
        {
            temp += double(queryVector[ki] * m_Data[ki]);
        }
        score = temp;
    }
    else 
        return;
}

// 实现加密分割操作：1. 通过随机数将数据分割为两部分， 2. 将两部分拼接，形成加密后的双倍长度向量
void RBTreeNode::enc_dataSplit(vector<bool> arry_S)
{
    vector<double> m1_Data = m_Data;
    vector<double> m2_Data = m_Data;

    int seed = ::time(nullptr);  // 使用Linux兼容的时间函数
    cv::RNG rng(seed);

    int dimen = arry_S.size();
    int i;

    for (i = 0; i < dimen; i++)
    {
        if (!arry_S[i])
        {
            double ran = rng.uniform(0.0, 1.0);  // 使用OpenCV的随机数生成
            m1_Data[i] = ran;
            m2_Data[i] -= ran;
        }
    }

    for (i = 0; i < dimen; i++)
    {
        m1_Data.push_back(m2_Data[i]);
    }
    m_Data = m1_Data;
}


