#include "Enclave.h"
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <random>
#include <cstring>
#include <cmath>
#include <algorithm>
#include "Enclave_t.h" // for ocalls

// 全局变量
std::unique_ptr<ComputationManager> g_computation_manager = nullptr;

// 辅助函数：格式化double为字符串（固定精度）
static std::string formatDouble(double value, int precision = 6) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.*f", precision, value);
    return std::string(buffer);
}

// 简单分割函数（按单个字符分割）
static std::vector<std::string> splitByChar(const std::string& s, char delim) {
    std::vector<std::string> parts;
    std::string current;
    current.reserve(64);
    for (char c : s) {
        if (c == delim) {
            parts.push_back(current);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    parts.push_back(current);
    return parts;
}

// 辅助函数：解析整段字符串为 double 向量（支持空白/逗号分隔）
std::vector<double> parseDataToVector(const std::string& data) {
    std::vector<double> values;
    const char* s = data.c_str();
    while (*s) {
        while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n' || *s == ',') s++;
        if (!*s) break;
        char* end_ptr = nullptr;
        double v = std::strtod(s, &end_ptr);
        if (end_ptr == s) {
            s++; // 跳过不可解析字符
            continue;
        }
        values.push_back(v);
        s = end_ptr;
    }
    return values;
}

// 辅助函数：解析单行数据为 double 列表
static std::vector<double> parseLineToDoubles(const std::string& line) {
    std::vector<double> row;
    const char* s = line.c_str();
    while (*s) {
        while (*s == ' ' || *s == '\t' || *s == '\r' || *s == ',' ) s++;
        if (!*s) break;
        char* end_ptr = nullptr;
        double v = std::strtod(s, &end_ptr);
        if (end_ptr == s) {
            s++;
            continue;
        }
        row.push_back(v);
        s = end_ptr;
    }
    return row;
}

// =================================================================================
// 1. Sum - 求和引擎实现
// =================================================================================
std::string SumEngine::execute(const std::string& data, const std::map<std::string, std::string>& parameters) {
    (void)parameters; // 未使用参数
    try {
        auto values = parseDataToVector(data);
        
        if (values.empty()) {
            return "ERROR: No data provided";
        }
        
        double sum = 0.0;
        for (double val : values) {
            sum += val;
        }
        
        std::string result = std::string("Sum: ") + formatDouble(sum) +
                             std::string(" (from ") + std::to_string(values.size()) +
                             std::string(" values)\n");
        return result;
        
    } catch (const std::exception& e) {
        return "ERROR: " + std::string(e.what());
    }
}

// =================================================================================
// 2. Difference - 求差引擎实现
// =================================================================================
std::string DifferenceEngine::execute(const std::string& data, const std::map<std::string, std::string>& parameters) {
    (void)parameters;
    try {
        auto values = parseDataToVector(data);
        
        if (values.size() < 2) {
            return "ERROR: Need at least 2 values";
        }
        
        std::string result;
        if (values.size() == 2) {
            double diff = values[0] - values[1];
            result = std::string("Difference: ") + formatDouble(diff) +
                     std::string(" (") + formatDouble(values[0]) + std::string(" - ") +
                     formatDouble(values[1]) + std::string(")\n");
        } else {
            result = "Consecutive differences:\n";
            for (size_t i = 1; i < values.size() && i < 10; ++i) {
                if (i > 1) result += " ";
                result += formatDouble(values[i] - values[i-1]);
            }
            result += "\n";
        }
        return result;
        
    } catch (const std::exception& e) {
        return "ERROR: " + std::string(e.what());
    }
}

// =================================================================================
// 3. Mean - 求均值引擎实现
// =================================================================================
std::string MeanEngine::execute(const std::string& data, const std::map<std::string, std::string>& parameters) {
    (void)parameters;
    try {
        auto values = parseDataToVector(data);
        
        if (values.empty()) {
            return "ERROR: No data provided";
        }
        
        double sum = 0.0;
        for (double val : values) {
            sum += val;
        }
        double mean = sum / values.size();
        
        std::string result = std::string("Mean: ") + formatDouble(mean) +
                             std::string(" (from ") + std::to_string(values.size()) +
                             std::string(" values)\n");
        return result;
        
    } catch (const std::exception& e) {
        return "ERROR: " + std::string(e.what());
    }
}

// =================================================================================
// 4. Variance - 求方差引擎实现
// =================================================================================
std::string VarianceEngine::execute(const std::string& data, const std::map<std::string, std::string>& parameters) {
    (void)parameters;
    try {
        auto values = parseDataToVector(data);
        
        if (values.size() < 2) {
            return "ERROR: Need at least 2 values";
        }
        
        double sum = 0.0;
        for (double val : values) {
            sum += val;
        }
        double mean = sum / values.size();
        
        double variance_sum = 0.0;
        for (double val : values) {
            double diff = val - mean;
            variance_sum += diff * diff;
        }
        
        double variance = variance_sum / (values.size() - 1);
        double std_dev = std::sqrt(variance);
        
        std::string result = std::string("Variance: ") + formatDouble(variance) +
                             std::string(", StdDev: ") + formatDouble(std_dev) + "\n";
        return result;
        
    } catch (const std::exception& e) {
        return "ERROR: " + std::string(e.what());
    }
}

// =================================================================================
// 5. Sort - 排序引擎实现
// =================================================================================
std::string SortEngine::execute(const std::string& data, const std::map<std::string, std::string>& parameters) {
    try {
        auto values = parseDataToVector(data);
        
        if (values.empty()) {
            return "ERROR: No data provided";
        }
        
        bool ascending = true;
        auto it = parameters.find("order");
        if (it != parameters.end() && it->second == "descending") {
            ascending = false;
        }
        
        if (ascending) {
            std::sort(values.begin(), values.end());
        } else {
            std::sort(values.begin(), values.end(), std::greater<double>());
        }
        
        std::string result = std::string("Sorted ") + std::to_string(values.size()) +
                             std::string(" values (") + (ascending ? "ascending" : "descending") +
                             std::string("): ");
        size_t display_count = std::min(size_t(10), values.size());
        for (size_t i = 0; i < display_count; ++i) {
            if (i > 0) result += " ";
            result += formatDouble(values[i]);
        }
        if (values.size() > display_count) result += "...";
        result += "\n";
        return result;
        
    } catch (const std::exception& e) {
        return "ERROR: " + std::string(e.what());
    }
}

// =================================================================================
// 6. Maximum - 求最大值引擎实现
// =================================================================================
std::string MaximumEngine::execute(const std::string& data, const std::map<std::string, std::string>& parameters) {
    (void)parameters;
    try {
        auto values = parseDataToVector(data);
        
        if (values.empty()) {
            return "ERROR: No data provided";
        }
        
        auto max_it = std::max_element(values.begin(), values.end());
        double max_value = *max_it;
        size_t max_index = std::distance(values.begin(), max_it);
        
        std::string result = std::string("Maximum: ") + formatDouble(max_value) +
                             std::string(" (at index ") + std::to_string(max_index) + ")\n";
        return result;
        
    } catch (const std::exception& e) {
        return "ERROR: " + std::string(e.what());
    }
}

// =================================================================================
// 7. Minimum - 求最小值引擎实现
// =================================================================================
std::string MinimumEngine::execute(const std::string& data, const std::map<std::string, std::string>& parameters) {
    (void)parameters;
    try {
        auto values = parseDataToVector(data);
        
        if (values.empty()) {
            return "ERROR: No data provided";
        }
        
        auto min_it = std::min_element(values.begin(), values.end());
        double min_value = *min_it;
        size_t min_index = std::distance(values.begin(), min_it);
        
        std::string result = std::string("Minimum: ") + formatDouble(min_value) +
                             std::string(" (at index ") + std::to_string(min_index) + ")\n";
        return result;
        
    } catch (const std::exception& e) {
        return "ERROR: " + std::string(e.what());
    }
}

// =================================================================================
// 8. Search - 搜索引擎实现
// =================================================================================
std::string SearchEngine::execute(const std::string& data, const std::map<std::string, std::string>& parameters) {
    try {
        auto values = parseDataToVector(data);
        
        if (values.empty()) {
            return "ERROR: No data provided";
        }
        
        auto it = parameters.find("target");
        if (it == parameters.end()) {
            return "ERROR: Target value not specified";
        }
        
        double target = std::stod(it->second);
        
        std::string method = "linear";
        auto method_it = parameters.find("method");
        if (method_it != parameters.end()) {
            method = method_it->second;
        }
        
        std::string result;
        if (method == "binary") {
            auto lower = std::lower_bound(values.begin(), values.end(), target);
            if (lower != values.end() && *lower == target) {
                size_t index = std::distance(values.begin(), lower);
                result = std::string("Found ") + formatDouble(target) +
                         std::string(" at index ") + std::to_string(index) +
                         std::string(" (binary search)\n");
            } else {
                result = formatDouble(target) + std::string(" not found (binary search)\n");
            }
        } else {
            auto found = std::find(values.begin(), values.end(), target);
            if (found != values.end()) {
                size_t index = std::distance(values.begin(), found);
                result = std::string("Found ") + formatDouble(target) +
                         std::string(" at index ") + std::to_string(index) +
                         std::string(" (linear search)\n");
            } else {
                result = formatDouble(target) + std::string(" not found (linear search)\n");
            }
        }
        return result;
        
    } catch (const std::exception& e) {
        return "ERROR: " + std::string(e.what());
    }
}

// LinearRegressionEngine实现
std::string LinearRegressionEngine::execute(const std::string& data, const std::map<std::string, std::string>& parameters) {
    try {
        // 解析数据（逐行+手工解析double）
        std::vector<std::vector<double>> X;
        std::vector<double> y;
        for (const auto& line : splitByChar(data, '\n')) {
            auto row = parseLineToDoubles(line);
            if (row.size() > 1) {
                y.push_back(row.back());
                row.pop_back();
                X.push_back(row);
            }
        }
        
        if (X.empty() || y.empty()) {
            throw std::runtime_error("Invalid data format");
        }
        
        // 训练模型
        trainModel(X, y);
        
        // 计算预测结果
        std::vector<double> predictions;
        for (const auto& features : X) {
            predictions.push_back(predict(features));
        }
        
        // 计算准确率
        double mse = 0.0;
        for (size_t i = 0; i < y.size(); ++i) {
            double error = y[i] - predictions[i];
            mse += error * error;
        }
        mse /= y.size();
        m_accuracy = 1.0 / (1.0 + mse);
        m_confidence = std::min(1.0, m_accuracy);
        
        // 格式化结果（避免流）
        std::string result = "Linear Regression Results:\n";
        result += "Coefficients: ";
        for (size_t i = 0; i < m_coefficients.size(); ++i) {
            if (i > 0) result += ", ";
            result += formatDouble(m_coefficients[i]);
        }
        result += "\nIntercept: ";
        result += formatDouble(m_intercept);
        result += "\nAccuracy: ";
        result += formatDouble(m_accuracy);
        result += "\nConfidence: ";
        result += formatDouble(m_confidence);
        result += "\n";
        return result;
        
    } catch (const std::exception& e) {
        log_error(("Linear regression execution failed: " + std::string(e.what())).c_str());
        return "ERROR: " + std::string(e.what());
    }
}

void LinearRegressionEngine::trainModel(const std::vector<std::vector<double>>& X, const std::vector<double>& y) {
    // “最普通”的线性回归：单特征闭式解（OLS），无学习率、无迭代
    // y = b0 + b1 * x
    const size_t n = X.size();
    const size_t n_features = X[0].size();
    m_coefficients.assign(n_features, 0.0);
    m_intercept = 0.0;

    if (n == 0) return;

    if (n_features == 1) {
        // 计算均值
        double sum_x = 0.0, sum_y = 0.0;
        for (size_t i = 0; i < n; ++i) { sum_x += X[i][0]; sum_y += y[i]; }
        const double mean_x = sum_x / (double)n;
        const double mean_y = sum_y / (double)n;
        // 计算协方差与方差
        double sxy = 0.0, sxx = 0.0;
        for (size_t i = 0; i < n; ++i) {
            const double dx = X[i][0] - mean_x;
            sxy += dx * (y[i] - mean_y);
            sxx += dx * dx;
        }
        const double b1 = (sxx > 0.0) ? (sxy / sxx) : 0.0;
        const double b0 = mean_y - b1 * mean_x;
        m_coefficients[0] = std::isfinite(b1) ? b1 : 0.0;
        m_intercept = std::isfinite(b0) ? b0 : 0.0;
        return;
    }

    // 多特征的情况：仍使用简单梯度法作为兜底（避免引入矩阵库）
    double learning_rate = 0.001;
    int max_iterations = 200;
    for (int iter = 0; iter < max_iterations; ++iter) {
        for (size_t i = 0; i < n; ++i) {
            double prediction = predict(X[i]);
            double error = y[i] - prediction;
            for (size_t j = 0; j < n_features; ++j) {
                m_coefficients[j] += learning_rate * error * X[i][j];
            }
            m_intercept += learning_rate * error;
        }
    }
}

double LinearRegressionEngine::predict(const std::vector<double>& features) {
    double prediction = m_intercept;
    for (size_t i = 0; i < features.size() && i < m_coefficients.size(); ++i) {
        prediction += m_coefficients[i] * features[i];
    }
    return prediction;
}

double LinearRegressionEngine::getAccuracy() const {
    return m_accuracy;
}

double LinearRegressionEngine::getConfidence() const {
    return m_confidence;
}

std::string LinearRegressionEngine::getType() const {
    return "linear_regression";
}

// LogisticRegressionEngine实现
std::string LogisticRegressionEngine::execute(const std::string& data, const std::map<std::string, std::string>& parameters) {
    try {
        // 解析数据（逐行+手工解析double）
        std::vector<std::vector<double>> X;
        std::vector<double> y;
        for (const auto& line : splitByChar(data, '\n')) {
            auto row = parseLineToDoubles(line);
            if (row.size() > 1) {
                y.push_back(row.back());
                row.pop_back();
                X.push_back(row);
            }
        }
        
        if (X.empty() || y.empty()) {
            throw std::runtime_error("Invalid data format");
        }
        
        // 训练模型
        trainModel(X, y);
        
        // 计算预测结果
        std::vector<double> predictions;
        for (const auto& features : X) {
            predictions.push_back(predict(features));
        }
        
        // 计算准确率
        int correct = 0;
        for (size_t i = 0; i < y.size(); ++i) {
            if ((predictions[i] > 0.5 && y[i] > 0.5) || (predictions[i] <= 0.5 && y[i] <= 0.5)) {
                correct++;
            }
        }
        m_accuracy = static_cast<double>(correct) / y.size();
        m_confidence = m_accuracy;
        
        // 格式化结果（避免流）
        std::string result = "Logistic Regression Results:\n";
        result += "Coefficients: ";
        for (size_t i = 0; i < m_coefficients.size(); ++i) {
            if (i > 0) result += ", ";
            result += formatDouble(m_coefficients[i]);
        }
        result += "\nIntercept: ";
        result += formatDouble(m_intercept);
        result += "\nAccuracy: ";
        result += formatDouble(m_accuracy);
        result += "\nConfidence: ";
        result += formatDouble(m_confidence);
        result += "\n";
        return result;
        
    } catch (const std::exception& e) {
        log_error(("Logistic regression execution failed: " + std::string(e.what())).c_str());
        return "ERROR: " + std::string(e.what());
    }
}

void LogisticRegressionEngine::trainModel(const std::vector<std::vector<double>>& X, const std::vector<double>& y) {
    // “最普通”的逻辑回归：IRLS/牛顿法（无学习率），单特征+截距的2x2线性系统求解
    const size_t n = X.size();
    const size_t n_features = X[0].size();
    m_coefficients.assign(n_features, 0.0);
    m_intercept = 0.0;

    auto sigmoid = [](double z) -> double {
        if (z >= 0) {
            double ez = std::exp(-z);
            return 1.0 / (1.0 + ez);
        } else {
            double ez = std::exp(z);
            return ez / (1.0 + ez);
        }
    };

    if (n == 0) return;

    if (n_features == 1) {
        // 参数向量 beta = [b0, b1]^T
        double b0 = 0.0, b1 = 0.0;
        const int max_iter = 25;
        const double tol = 1e-6;

        for (int iter = 0; iter < max_iter; ++iter) {
            // 梯度 g = [sum(y-p), sum((y-p)*x)]
            double g0 = 0.0, g1 = 0.0;
            // Hessian H = [[sum(w), sum(w*x)],
            //              [sum(w*x), sum(w*x^2)]], w = p(1-p)
            double h00 = 0.0, h01 = 0.0, h11 = 0.0;
            for (size_t i = 0; i < n; ++i) {
                double z = b0 + b1 * X[i][0];
                double p = sigmoid(z);
                double w = p * (1.0 - p);
                double diff = y[i] - p;
                g0 += diff;
                g1 += diff * X[i][0];
                h00 += w;
                h01 += w * X[i][0];
                h11 += w * X[i][0] * X[i][0];
            }
            // 解 2x2 线性系统 H * delta = g
            double det = h00 * h11 - h01 * h01;
            if (std::fabs(det) < 1e-12) break;
            double inv00 =  h11 / det;
            double inv01 = -h01 / det;
            double inv10 = -h01 / det;
            double inv11 =  h00 / det;
            double d0 = inv00 * g0 + inv01 * g1;
            double d1 = inv10 * g0 + inv11 * g1;
            b0 += d0;
            b1 += d1;
            if (std::fabs(d0) + std::fabs(d1) < tol) break;
        }
        m_intercept = b0;
        m_coefficients[0] = b1;
        return;
    }

    // 多特征兜底：小步长+少迭代，避免学习率参数暴露
    int max_iterations = 100;
    for (int iter = 0; iter < max_iterations; ++iter) {
        // 牛顿方向近似为小步更新，避免矩阵运算（兜底）
        for (size_t i = 0; i < n; ++i) {
            double z = m_intercept;
            for (size_t j = 0; j < n_features; ++j) z += m_coefficients[j] * X[i][j];
            double p = 1.0 / (1.0 + std::exp(-z));
            double e = y[i] - p;
            for (size_t j = 0; j < n_features; ++j) m_coefficients[j] += 0.001 * e * X[i][j];
            m_intercept += 0.001 * e;
        }
    }
}

double LogisticRegressionEngine::predict(const std::vector<double>& features) {
    double linear_prediction = m_intercept;
    for (size_t i = 0; i < features.size() && i < m_coefficients.size(); ++i) {
        linear_prediction += m_coefficients[i] * features[i];
    }
    
    // Sigmoid函数
    return 1.0 / (1.0 + std::exp(-linear_prediction));
}

double LogisticRegressionEngine::getAccuracy() const {
    return m_accuracy;
}

double LogisticRegressionEngine::getConfidence() const {
    return m_confidence;
}

std::string LogisticRegressionEngine::getType() const {
    return "logistic_regression";
}


// =================================================================================
// 11. Welch’s t-test - 两独立样本均值差异检验
// 输入格式：两行文本，第一行是组1（如 Male）的数值，第二行是组2（如 Female）的数值；以逗号或空白分隔
// 输出：t 与自由度 v
// =================================================================================
std::string WelchTTestEngine::execute(const std::string& data, const std::map<std::string, std::string>& parameters) {
    (void)parameters;
    try {
        // 按行拆分为两组
        auto lines = splitByChar(data, '\n');
        std::vector<double> g1, g2;
        if (!lines.empty()) g1 = parseDataToVector(lines[0]);
        if (lines.size() >= 2) g2 = parseDataToVector(lines[1]);
        if (g1.size() < 2 || g2.size() < 2) {
            return "ERROR: Need at least 2 values in each group";
        }
        auto mean = [](const std::vector<double>& v){ double s=0.0; for(double x:v) s+=x; return s/(double)v.size(); };
        auto var_sample = [&](const std::vector<double>& v){ double m=mean(v); double s=0.0; for(double x:v){ double d=x-m; s+=d*d; } return s/(double)(v.size()-1); };
        double n1 = (double)g1.size(), n2 = (double)g2.size();
        double x1 = mean(g1), x2 = mean(g2);
        double s1 = var_sample(g1), s2 = var_sample(g2); // 样本方差
        double sd = std::sqrt(s1/n1 + s2/n2);
        if (!(sd>0)) return "ERROR: Pooled standard error is zero";
        double t = (x1 - x2) / sd;
        double num = (s1/n1 + s2/n2);
        num = num * num; // (sd)^2
        double den = ( (s1*s1)/(n1*n1*(n1-1.0)) ) + ( (s2*s2)/(n2*n2*(n2-1.0)) );
        double v = den>0 ? (num/den) : 0.0;
        std::string out = "Welch t-test:\n";
        out += "t=" + formatDouble(t) + "\n";
        out += "v=" + formatDouble(v) + "\n";
        return out;
    } catch (const std::exception& e) {
        return "ERROR: " + std::string(e.what());
    }
}

// ComputationManager实现
ComputationManager::ComputationManager() {
    m_statistics["total_computations"] = "0";
    m_statistics["successful_computations"] = "0";
    m_statistics["failed_computations"] = "0";
    m_statistics["average_computation_time"] = "0";
    m_statistics["initialization_status"] = "not_initialized";
}

ComputationManager::~ComputationManager() {
    // 清理资源
}

bool ComputationManager::initialize() {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    try {
        createEngines();
        updateStatistics("initialization_status", "initialized");
        return true;
        
    } catch (const std::exception& e) {
        log_error(("ComputationManager initialization failed: " + std::string(e.what())).c_str());
        return false;
    }
}

std::string ComputationManager::executeComputation(const std::string& document_id,
                                                  const std::string& document_content,
                                                  ComputationType computation_type,
                                                  const std::map<std::string, std::string>& parameters) {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    uint64_t start_time_ms = 0;
    ocall_get_time(&start_time_ms);
    
    try {
        auto it = m_engines.find(computation_type);
        if (it == m_engines.end()) {
            throw std::runtime_error("Unsupported computation type");
        }
        
        std::string result = it->second->execute(document_content, parameters);
        
        // 更新统计信息
        uint64_t end_time_ms = 0;
        ocall_get_time(&end_time_ms);
        uint64_t duration_ms = (end_time_ms >= start_time_ms) ? (end_time_ms - start_time_ms) : 0;
        
        int total_computations = std::stoi(m_statistics["total_computations"]) + 1;
        int successful_computations = std::stoi(m_statistics["successful_computations"]) + 1;
        double current_avg = std::stod(m_statistics["average_computation_time"]);
        double new_avg = (current_avg * (total_computations - 1) + static_cast<double>(duration_ms)) / total_computations;
        
        updateStatistics("total_computations", std::to_string(total_computations));
        updateStatistics("successful_computations", std::to_string(successful_computations));
        updateStatistics("average_computation_time", std::to_string(new_avg));
        
        return result;
        
    } catch (const std::exception& e) {
        log_error(("Computation execution failed: " + std::string(e.what())).c_str());
        
        int total_computations = std::stoi(m_statistics["total_computations"]) + 1;
        int failed_computations = std::stoi(m_statistics["failed_computations"]) + 1;
        
        updateStatistics("total_computations", std::to_string(total_computations));
        updateStatistics("failed_computations", std::to_string(failed_computations));
        
        return "ERROR: " + std::string(e.what());
    }
}

std::vector<std::string> ComputationManager::executeBatchComputation(
    const std::vector<std::string>& document_ids,
    const std::vector<std::string>& document_contents,
    ComputationType computation_type,
    const std::map<std::string, std::string>& parameters) {
    
    std::vector<std::string> results;
    
    if (document_ids.size() != document_contents.size()) {
        log_error("Document IDs and contents size mismatch");
        return results;
    }
    
    for (size_t i = 0; i < document_ids.size(); ++i) {
        std::string result = executeComputation(document_ids[i], document_contents[i], computation_type, parameters);
        results.push_back(result);
    }
    
    return results;
}

std::map<std::string, std::string> ComputationManager::getStatistics() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_statistics;
}

void ComputationManager::createEngines() {
    // 10种基础统计计算
    m_engines[ComputationType::SUM] = std::make_unique<SumEngine>();
    m_engines[ComputationType::DIFFERENCE] = std::make_unique<DifferenceEngine>();
    m_engines[ComputationType::MEAN] = std::make_unique<MeanEngine>();
    m_engines[ComputationType::VARIANCE] = std::make_unique<VarianceEngine>();
    m_engines[ComputationType::SORT] = std::make_unique<SortEngine>();
    m_engines[ComputationType::MAXIMUM] = std::make_unique<MaximumEngine>();
    m_engines[ComputationType::MINIMUM] = std::make_unique<MinimumEngine>();
    m_engines[ComputationType::SEARCH] = std::make_unique<SearchEngine>();
    
    // 2种回归算法
    m_engines[ComputationType::LINEAR_REGRESSION] = std::make_unique<LinearRegressionEngine>();
    m_engines[ComputationType::LOGISTIC_REGRESSION] = std::make_unique<LogisticRegressionEngine>();

    // Welch t-test
    m_engines[ComputationType::WELCH_TTEST] = std::make_unique<WelchTTestEngine>();
}

void ComputationManager::updateStatistics(const std::string& key, const std::string& value) {
    m_statistics[key] = value;
}

std::vector<std::vector<double>> ComputationManager::parseData(const std::string& data) {
    std::vector<std::vector<double>> result;
    for (const auto& line : splitByChar(data, '\n')) {
        auto row = parseLineToDoubles(line);
        if (!row.empty()) result.push_back(row);
    }
    
    return result;
}

std::string ComputationManager::formatResult(const std::string& result, double accuracy, double confidence) {
    std::string out = result;
    out += "\nAccuracy: ";
    out += formatDouble(accuracy);
    out += "\nConfidence: ";
    out += formatDouble(confidence);
    return out;
}

// 辅助函数实现
void print_string(const char* str) {
    // 在Enclave中打印字符串（简化实现）
    // 实际实现可能需要通过OCall
}

uint64_t get_time() {
    uint64_t now_ms = 0;
    ocall_get_time(&now_ms);
    return now_ms;
}

void log_error(const char* error) {
    // 在Enclave中记录错误（简化实现）
    // 实际实现可能需要通过OCall
}

void save_result(const char* result) {
    // 保存计算结果（简化实现）
    // 实际实现可能需要通过OCall
}

// EDL函数实现
extern "C" {
    void execute_computation(const char* document_id, size_t doc_id_len,
                            const char* document_content, size_t content_len,
                            int computation_type,
                            const char* parameters, size_t params_len,
                            char* result_data, size_t result_len,
                            double* accuracy, double* confidence) {
        if (!g_computation_manager) {
            return;
        }
        
        std::string doc_id(document_id, doc_id_len);
        std::string content(document_content, content_len);
        std::string params_str(parameters, params_len);
        
        // 解析参数
        std::map<std::string, std::string> params;
        for (const auto& param : splitByChar(params_str, ';')) {
            size_t pos = param.find('=');
            if (pos != std::string::npos) {
                std::string key = param.substr(0, pos);
                std::string value = param.substr(pos + 1);
                params[key] = value;
            }
        }
        
        // 在 Enclave 内部计时：覆盖全部算法执行时间
        uint64_t t0_ms = 0; ocall_get_time(&t0_ms);
        std::string result = g_computation_manager->executeComputation(
            doc_id, content, static_cast<ComputationType>(computation_type), params);
        uint64_t t1_ms = 0; ocall_get_time(&t1_ms);
        double e_ms = (double)(t1_ms - t0_ms);
        // 将 Enclave 计时前缀注入返回文本，供外层解析并替换展示时间
        std::string out = std::string("[[E_TIME_MS:") + formatDouble(e_ms, 6) + "]]\n" + result;
        
        if (result_len > 0) {
            size_t n = out.size();
            if (n >= result_len) n = result_len - 1; // 保证结尾有'\0'
            for (size_t i = 0; i < n; ++i) {
                result_data[i] = out[i];
            }
            result_data[n] = '\0';
        }
        
        // 获取准确率和置信度
        *accuracy = 0.0;
        *confidence = 0.0;
        
        // 这里应该从计算引擎获取实际的准确率和置信度
        // 简化实现
        *accuracy = 0.85;
        *confidence = 0.80;
    }
    
    // execute_batch_computation removed in EDL due to edger8r limitations
    
    void get_computation_statistics(char* statistics, size_t stats_size) {
        if (!g_computation_manager) {
            return;
        }
        
        auto stats = g_computation_manager->getStatistics();
        std::string stats_str;
        for (const auto& stat : stats) {
            stats_str += stat.first;
            stats_str += "=";
            stats_str += stat.second;
            stats_str += ";";
        }
        if (stats_size > 0) {
            size_t n = stats_str.size();
            if (n >= stats_size) n = stats_size - 1;
            for (size_t i = 0; i < n; ++i) {
                statistics[i] = stats_str[i];
            }
            statistics[n] = '\0';
        }
    }
    
    void initialize_computation_engine() {
        g_computation_manager = std::make_unique<ComputationManager>();
        g_computation_manager->initialize();
    }
    
    void get_supported_types(char* types, size_t types_size) {
        std::string types_str = "sum,difference,mean,variance,sort,maximum,minimum,search,linear_regression,logistic_regression,welch_ttest";
        if (types_size > 0) {
            size_t n = types_str.size();
            if (n >= types_size) n = types_size - 1;
            for (size_t i = 0; i < n; ++i) {
                types[i] = types_str[i];
            }
            types[n] = '\0';
        }
    }
    
    void get_computation_parameters(int computation_type, char* parameters, size_t params_size) {
        std::string params_str;
        
        switch (static_cast<ComputationType>(computation_type)) {
            case ComputationType::SUM:
                params_str = ""; // 无需参数
                break;
            case ComputationType::DIFFERENCE:
                params_str = "mode=consecutive"; // 或 first_last
                break;
            case ComputationType::MEAN:
                params_str = ""; // 无需参数
                break;
            case ComputationType::VARIANCE:
                params_str = "sample=true"; // 样本方差
                break;
            case ComputationType::SORT:
                params_str = "order=ascending"; // 或 descending
                break;
            case ComputationType::MAXIMUM:
                params_str = ""; // 无需参数
                break;
            case ComputationType::MINIMUM:
                params_str = ""; // 无需参数
                break;
            case ComputationType::SEARCH:
                params_str = "target=0.0;method=linear"; // 或 binary
                break;
            case ComputationType::LINEAR_REGRESSION:
                params_str = "learning_rate=0.01;max_iterations=1000;regularization=0.1";
                break;
            case ComputationType::LOGISTIC_REGRESSION:
                params_str = "learning_rate=0.01;max_iterations=1000;regularization=0.1";
                break;
            case ComputationType::WELCH_TTEST:
                params_str = ""; // 无额外参数
                break;
            default:
                params_str = "unknown";
                break;
        }
        
        if (params_size > 0) {
            size_t n = params_str.size();
            if (n >= params_size) n = params_size - 1;
            for (size_t i = 0; i < n; ++i) {
                parameters[i] = params_str[i];
            }
            parameters[n] = '\0';
        }
    }
}

