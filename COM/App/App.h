#ifndef APP_H
#define APP_H

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <thread>
#include <atomic>
#include <mutex>
#include <condition_variable>

// SGX includes
#include "sgx_urts.h"
#include "Enclave_u.h"
#include "CSVLoader.h"
#include "HttpServer.h"

// 计算类型枚举 - 基于实际需求
enum class ComputationType {
    SUM = 0,                    // 求和
    DIFFERENCE = 1,             // 求差
    MEAN = 2,                   // 求均值
    VARIANCE = 3,               // 求方差
    SORT = 4,                   // 排序
    MAXIMUM = 5,                // 求最大值
    MINIMUM = 6,                // 求最小值
    SEARCH = 7,                 // 搜索(线性/二分)
    LINEAR_REGRESSION = 8,      // 线性回归
    LOGISTIC_REGRESSION = 9,    // 逻辑回归
    WELCH_TTEST = 10            // Welch’s t-test（两独立样本均值差异）
};

// 计算结果结构
struct ComputationResult {
    std::string result_id;
    std::string computation_type;
    std::string result_data;
    double accuracy;
    double confidence;
    std::string timestamp;
};

class ComputationService {
public:
    ComputationService();
    ~ComputationService();
    
    // 初始化计算服务
    bool initialize(const std::string& config_path = "config.ini");
    
    // 启动计算服务
    bool start();
    
    // 停止计算服务
    void stop();
    
    // 执行计算
    ComputationResult executeComputation(
        const std::string& document_id,
        const std::string& document_content,
        ComputationType computation_type,
        const std::map<std::string, std::string>& parameters = {}
    );
    
    // 批量执行计算
    std::vector<ComputationResult> executeBatchComputation(
        const std::vector<std::string>& document_ids,
        const std::vector<std::string>& document_contents,
        ComputationType computation_type,
        const std::map<std::string, std::string>& parameters = {}
    );
    
    // 获取支持的计算类型
    std::vector<std::string> getSupportedComputationTypes();
    
    // 获取计算参数说明
    std::map<std::string, std::string> getComputationParameters(ComputationType computation_type);
    
    // 获取服务状态
    bool isRunning() const;
    
    // 获取统计信息
    std::map<std::string, std::string> getStatistics() const;
    
    // 辅助方法：将ComputationType转换为字符串
    static std::string computationTypeToString(ComputationType type);

    // 新增：CSV 数据集接入与预处理
    bool loadCsvDatasetDefault(const std::string& dataset_id, const std::string& file_path);
    bool loadCsvDatasetWithOptions(const std::string& dataset_id, const std::string& file_path, const CSVLoader::PreprocessOptions& opts);
    // 将已加载数据集作为输入运行某个计算引擎（把数值矩阵序列化为文本喂给 Enclave）
    ComputationResult executeOnDataset(const std::string& dataset_id, ComputationType computation_type, const std::map<std::string,std::string>& parameters = {});

    // 序列化获取（调试）
    bool getDatasetNumericText(const std::string& dataset_id, std::string& out_text) const;

private:
    // SGX相关
    sgx_enclave_id_t m_enclave_id;
    bool m_enclave_created;
    
    // 服务状态
    std::atomic<bool> m_running;
    std::thread m_service_thread;
    std::mutex m_mutex;
    std::condition_variable m_cv;
    
    // 配置
    std::string m_config_path;
    int m_port;
    std::string m_host;
    int m_max_connections;
    
    // 统计信息
    mutable std::mutex m_stats_mutex;
    std::map<std::string, std::string> m_statistics;
    
    // 私有方法
    bool createEnclave();
    void destroyEnclave();
    bool loadConfiguration();
    void updateStatistics(const std::string& key, const std::string& value);
    void serviceLoop();
    bool processClientRequest(const std::string& request, std::string& response);
    ComputationType stringToComputationType(const std::string& type_str);

    // 已加载数据集缓存（序列化为每行逗号分隔的数值，最后一列可为 y）
    std::map<std::string, std::string> m_numeric_datasets;
    // 记录每个数据集对应的原始 CSV 路径，便于按需提取真实标签列
    std::map<std::string, std::string> m_dataset_source_csv;

    // HTTP 服务（直接对接网页）
    HttpServer m_http;
    bool startHttp(int port = 8012, const std::string& host = "0.0.0.0");
    std::string httpHandle(const std::string& method, const std::string& path, const std::map<std::string,std::string>& headers, const std::string& body);
};

#endif // APP_H

