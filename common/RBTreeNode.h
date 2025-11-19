#pragma once

#include <vector>
#include <string>
#include <opencv2/core/core.hpp>
#include <opencv2/highgui/highgui.hpp>

using namespace std;
const int KEY_EXTEND = 0;

class RBTreeNode  
{
public:
    RBTreeNode* leftChild;
    RBTreeNode* rightChild;
    RBTreeNode* parent;
    vector<double> m_Data;
    string fileName;  // 改为string类型，适配Linux
    double score;
    bool tag;  // internal node: false; leaf node: true

public:
    RBTreeNode();
    ~RBTreeNode();

    void InitialLeaf(vector<double> vectorData, string fileNumber);  // 改为string参数
    void InitialInternalNode(RBTreeNode *left, RBTreeNode *right);
    void node_scoreCal(vector<double> queryVector);
    void enc_dataSplit(vector<bool> arry_S);
};
