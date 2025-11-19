#ifndef ENCLAVE_H
#define ENCLAVE_H

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <mutex>
#include <chrono>
#include <algorithm>
#include <numeric>

// SGX includes（精简，当前未使用seal/crypto接口）
#include "sgx_trts.h"
#include "sgx_utils.h"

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
    WELCH_TTEST = 10            // Welch’s t-test
};

// 计算引擎基类
class ComputationEngine {
public:
    virtual ~ComputationEngine() = default;
    virtual std::string execute(const std::string& data, const std::map<std::string, std::string>& parameters) = 0;
    virtual double getAccuracy() const = 0;
    virtual double getConfidence() const = 0;
    virtual std::string getType() const = 0;
};

// 1. 求和引擎
class SumEngine : public ComputationEngine {
public:
    std::string execute(const std::string& data, const std::map<std::string, std::string>& parameters) override;
    double getAccuracy() const override { return 1.0; }
    double getConfidence() const override { return 1.0; }
    std::string getType() const override { return "sum"; }
};

// 2. 求差引擎
class DifferenceEngine : public ComputationEngine {
public:
    std::string execute(const std::string& data, const std::map<std::string, std::string>& parameters) override;
    double getAccuracy() const override { return 1.0; }
    double getConfidence() const override { return 1.0; }
    std::string getType() const override { return "difference"; }
};

// 3. 求均值引擎
class MeanEngine : public ComputationEngine {
public:
    std::string execute(const std::string& data, const std::map<std::string, std::string>& parameters) override;
    double getAccuracy() const override { return 1.0; }
    double getConfidence() const override { return 1.0; }
    std::string getType() const override { return "mean"; }
};

// 4. 求方差引擎
class VarianceEngine : public ComputationEngine {
public:
    std::string execute(const std::string& data, const std::map<std::string, std::string>& parameters) override;
    double getAccuracy() const override { return 1.0; }
    double getConfidence() const override { return 1.0; }
    std::string getType() const override { return "variance"; }
};

// 5. 排序引擎
class SortEngine : public ComputationEngine {
public:
    std::string execute(const std::string& data, const std::map<std::string, std::string>& parameters) override;
    double getAccuracy() const override { return 1.0; }
    double getConfidence() const override { return 1.0; }
    std::string getType() const override { return "sort"; }
};

// 6. 求最大值引擎
class MaximumEngine : public ComputationEngine {
public:
    std::string execute(const std::string& data, const std::map<std::string, std::string>& parameters) override;
    double getAccuracy() const override { return 1.0; }
    double getConfidence() const override { return 1.0; }
    std::string getType() const override { return "maximum"; }
};

// 7. 求最小值引擎
class MinimumEngine : public ComputationEngine {
public:
    std::string execute(const std::string& data, const std::map<std::string, std::string>& parameters) override;
    double getAccuracy() const override { return 1.0; }
    double getConfidence() const override { return 1.0; }
    std::string getType() const override { return "minimum"; }
};

// 8. 搜索引擎
class SearchEngine : public ComputationEngine {
public:
    std::string execute(const std::string& data, const std::map<std::string, std::string>& parameters) override;
    double getAccuracy() const override { return 1.0; }
    double getConfidence() const override { return 1.0; }
    std::string getType() const override { return "search"; }
};

// 9. 线性回归计算引擎
class LinearRegressionEngine : public ComputationEngine {
public:
    std::string execute(const std::string& data, const std::map<std::string, std::string>& parameters) override;
    double getAccuracy() const override;
    double getConfidence() const override;
    std::string getType() const override;

private:
    double m_accuracy = 0.0;
    double m_confidence = 0.0;
    std::vector<double> m_coefficients;
    double m_intercept = 0.0;
    
    void trainModel(const std::vector<std::vector<double>>& X, const std::vector<double>& y);
    double predict(const std::vector<double>& features);
};

// 10. 逻辑回归计算引擎
class LogisticRegressionEngine : public ComputationEngine {
public:
    std::string execute(const std::string& data, const std::map<std::string, std::string>& parameters) override;
    double getAccuracy() const override;
    double getConfidence() const override;
    std::string getType() const override;

private:
    double m_accuracy = 0.0;
    double m_confidence = 0.0;
    std::vector<double> m_coefficients;
    double m_intercept = 0.0;
    
    void trainModel(const std::vector<std::vector<double>>& X, const std::vector<double>& y);
    double predict(const std::vector<double>& features);
};

// 11. Welch’s t-test 引擎（两独立样本，返回 t 与自由度 v）
class WelchTTestEngine : public ComputationEngine {
public:
    std::string execute(const std::string& data, const std::map<std::string, std::string>& parameters) override;
    double getAccuracy() const override { return 1.0; }
    double getConfidence() const override { return 1.0; }
    std::string getType() const override { return "welch_ttest"; }
};


// 计算管理器类
class ComputationManager {
public:
    ComputationManager();
    ~ComputationManager();
    
    // 初始化计算管理器
    bool initialize();
    
    // 执行计算
    std::string executeComputation(const std::string& document_id,
                                  const std::string& document_content,
                                  ComputationType computation_type,
                                  const std::map<std::string, std::string>& parameters);
    
    // 批量执行计算
    std::vector<std::string> executeBatchComputation(
        const std::vector<std::string>& document_ids,
        const std::vector<std::string>& document_contents,
        ComputationType computation_type,
        const std::map<std::string, std::string>& parameters
    );
    
    // 获取统计信息
    std::map<std::string, std::string> getStatistics() const;

private:
    std::map<ComputationType, std::unique_ptr<ComputationEngine>> m_engines;
    mutable std::mutex m_mutex;
    std::map<std::string, std::string> m_statistics;
    
    // 私有方法
    void createEngines();
    void updateStatistics(const std::string& key, const std::string& value);
    std::vector<std::vector<double>> parseData(const std::string& data);
    std::string formatResult(const std::string& result, double accuracy, double confidence);
};

// 全局变量
extern std::unique_ptr<ComputationManager> g_computation_manager;

// 辅助函数
void print_string(const char* str);
uint64_t get_time();
void log_error(const char* error);
void save_result(const char* result);

#endif // ENCLAVE_H

