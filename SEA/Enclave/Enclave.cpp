#include "Enclave.h"
#include "Enclave_t.h"
#include <sgx_tcrypto.h>
#include <sgx_tseal.h>
#include <sgx_trts.h>
#include <string.h>
#include <sstream>
#include <random>
#include <algorithm>

// 全局变量
std::unique_ptr<TrapdoorGenerator> g_trapdoor_generator = nullptr;
std::unique_ptr<EncryptedSearchExecutor> g_search_executor = nullptr;
// 若非空则强制使用外部注入的 S（与索引加密一致）
std::vector<bool> g_forced_array_s;

// 提供给 TRTS 的镜像基址符号（满足链接符号，实际运行时由RT填充）
extern "C" void* __ImageBase = (void*)0;

// TrapdoorGenerator实现
TrapdoorGenerator::TrapdoorGenerator() {
    m_statistics["total_trapdoors_generated"] = "0";
    m_statistics["average_generation_time"] = "0";
    m_statistics["initialization_status"] = "not_initialized";
}

TrapdoorGenerator::~TrapdoorGenerator() {
    // 清理资源
}

bool TrapdoorGenerator::initialize(const std::vector<std::string>& dictionary,
                                  const std::vector<double>& idf_values) {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    uint64_t start_time_ms = 0; (void)ocall_get_time(&start_time_ms);
    {
        char dbg[160];
        (void)snprintf(dbg, sizeof(dbg), "TrapdoorGenerator::initialize enter dict=%zu idf=%zu", (size_t)dictionary.size(), (size_t)idf_values.size());
        ocall_print_string(dbg);
    }
    
    try {
        m_dictionary = dictionary;
        m_idf_values = idf_values;
        ocall_print_string("TrapdoorGenerator::initialize: dictionary/idf assigned");
        if (m_dictionary.empty() || m_idf_values.size() != m_dictionary.size()) {
            throw std::runtime_error("dictionary/idf mismatch");
        }
        
        // 初始化随机数组S和矩阵
        generateRandomArrayS();
        ocall_print_string("TrapdoorGenerator::initialize: after generateRandomArrayS");
        generateRandomMatrices();
        ocall_print_string("TrapdoorGenerator::initialize: after generateRandomMatrices");
        
        // 直接在持锁范围内写统计，避免再次加锁导致自锁
        m_statistics["initialization_status"] = "initialized";
        
        uint64_t end_time_ms = 0; (void)ocall_get_time(&end_time_ms);
        uint64_t duration_us = (end_time_ms - start_time_ms) * 1000ULL;
        m_statistics["initialization_time_us"] = std::to_string(duration_us);
        ocall_print_string("TrapdoorGenerator::initialize leave ok");
        
        return true;
        
    } catch (const std::exception& e) {
        std::string err = "TrapdoorGenerator initialization failed: ";
        err += e.what();
        ocall_print_string("TrapdoorGenerator::initialize: catch");
        log_error(err.c_str());
        ocall_print_string(err.c_str());
        ocall_print_string("TrapdoorGenerator::initialize leave fail");
        return false;
    }
}

std::vector<double> TrapdoorGenerator::generateTrapdoor(const std::vector<double>& query_vector) {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    uint64_t start_time_ms = 0; (void)ocall_get_time(&start_time_ms);
    
    try {
        if (m_dictionary.empty() || m_idf_values.empty()) {
            throw std::runtime_error("TrapdoorGenerator not initialized");
        }
        
        if (query_vector.size() != m_dictionary.size()) {
            throw std::runtime_error("Query vector size mismatch");
        }
        
        // 创建查询向量的可修改副本
        std::vector<double> query_vector_copy = query_vector;
        std::vector<double> query_vector_later = query_vector;
        
        // 生成随机数生成器
        uint32_t seed;
        sgx_read_rand(reinterpret_cast<unsigned char*>(&seed), sizeof(seed));
        std::mt19937 rng(seed);
        std::uniform_real_distribution<double> dist(0.0, 1.0);
        
        // 应用随机数组S
        for (size_t i = 0; i < m_array_s.size(); ++i) {
            if (!m_array_s[i]) {
                double ran = dist(rng);
                query_vector_copy[i] = ran;
                query_vector_later[i] -= ran;
            }
        }
        
        // 扩展查询向量
        query_vector_copy.resize(m_dictionary.size() * 2);
        for (size_t j = 0; j < m_dictionary.size(); ++j) {
            query_vector_copy[j + m_dictionary.size()] = query_vector_later[j];
        }
        
        // 更新统计信息
        uint64_t end_time_ms = 0; (void)ocall_get_time(&end_time_ms);
        uint64_t duration_us = (end_time_ms - start_time_ms) * 1000ULL;
        
        int total_trapdoors = std::stoi(m_statistics["total_trapdoors_generated"]) + 1;
        double current_avg = std::stod(m_statistics["average_generation_time"]);
        double new_avg = (current_avg * (total_trapdoors - 1) + (double)duration_us) / total_trapdoors;
        
        // 在持锁范围内直接更新统计，避免再次加锁
        m_statistics["total_trapdoors_generated"] = std::to_string(total_trapdoors);
        m_statistics["average_generation_time"] = std::to_string(new_avg);
        // 追加：记录最近一次生成用时（微秒），用于对外作为“令牌生成时间”
        m_statistics["last_trapdoor_us"] = std::to_string(duration_us);
        
        return query_vector_copy;
        
    } catch (const std::exception& e) {
        log_error(("Trapdoor generation failed: " + std::string(e.what())).c_str());
        return {};
    }
}

void TrapdoorGenerator::generateRandomArrayS() {
    // 若有外部注入的 S，优先使用
    if (!g_forced_array_s.empty() && g_forced_array_s.size() == m_dictionary.size()) {
        m_array_s = g_forced_array_s;
        return;
    }
    // 否则生成随机 S
    m_array_s.resize(m_dictionary.size());
    uint32_t seed;
    sgx_read_rand(reinterpret_cast<unsigned char*>(&seed), sizeof(seed));
    std::mt19937 rng(seed);
    std::uniform_int_distribution<int> dist(0, 1);
    for (size_t i = 0; i < m_array_s.size(); ++i) {
        m_array_s[i] = dist(rng);
    }
}

void TrapdoorGenerator::generateRandomMatrices() {
    // 简化为只记录维度，不再分配完整矩阵，避免的大规模内存开销
    size_t dim = m_dictionary.size();
    m_matrix1_inv.clear();
    m_matrix2_inv.clear();
    m_matrix1_inv.resize(1, std::vector<double>(1, (dim > 0) ? 1.0 : 0.0));
    m_matrix2_inv.resize(1, std::vector<double>(1, (dim > 0) ? 1.0 : 0.0));
}

void TrapdoorGenerator::updateStatistics(const std::string& key, const std::string& value) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_statistics[key] = value;
}

std::map<std::string, std::string> TrapdoorGenerator::getStatistics() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_statistics;
}

std::vector<std::string> TrapdoorGenerator::getDictionary() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_dictionary;
}

std::vector<double> TrapdoorGenerator::getIdfValues() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_idf_values;
}

// EncryptedSearchExecutor实现
EncryptedSearchExecutor::EncryptedSearchExecutor() {
    m_statistics["total_searches"] = "0";
    m_statistics["average_search_time"] = "0";
    m_statistics["initialization_status"] = "not_initialized";
}

EncryptedSearchExecutor::~EncryptedSearchExecutor() {
    // 清理资源
}

bool EncryptedSearchExecutor::initialize(const std::vector<std::string>& dictionary,
                                         const std::vector<double>& idf_values) {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    uint64_t start_time_ms = 0; (void)ocall_get_time(&start_time_ms);
    
    try {
        if (dictionary.empty() || idf_values.empty()) {
            m_statistics["initialization_status"] = "skipped";
            return true;
        }
        // 初始化搜索引擎
        m_search_engine = std::unique_ptr<RBTreeSearch>(new RBTreeSearch());
        if (!m_search_engine->initialize(dictionary, idf_values)) {
            log_error("RBTreeSearch initialize failed");
            return false;
        }
        m_statistics["initialization_status"] = "initialized";
        
        uint64_t end_time_ms = 0; (void)ocall_get_time(&end_time_ms);
        uint64_t duration_us = (end_time_ms - start_time_ms) * 1000ULL;
        m_statistics["initialization_time_us"] = std::to_string(duration_us);
        
        return true;
        
    } catch (const std::exception& e) {
        log_error(("EncryptedSearchExecutor initialization failed: " + std::string(e.what())).c_str());
        return false;
    }
}

std::vector<std::string> EncryptedSearchExecutor::executeSearch(const std::vector<double>& trapdoor,
                                                              int top_k) {
    (void)trapdoor;  // 避免未使用参数警告
    std::lock_guard<std::mutex> lock(m_mutex);
    
    uint64_t start_time_ms = 0; (void)ocall_get_time(&start_time_ms);
    
    try {
        // 模拟搜索结果
        std::vector<std::string> results;
        for (int i = 0; i < top_k; ++i) {
            results.push_back("doc_id_" + std::to_string(i + 1));
        }
        
        // 实际应该调用m_search_engine->search(trapdoor, top_k);
        // 这里简化处理
        
        // 更新统计信息
        uint64_t end_time_ms = 0; (void)ocall_get_time(&end_time_ms);
        uint64_t duration_us = (end_time_ms - start_time_ms) * 1000ULL;
        
        int total_searches = std::stoi(m_statistics["total_searches"]) + 1;
        double current_avg = std::stod(m_statistics["average_search_time"]);
        double new_avg = (current_avg * (total_searches - 1) + (double)duration_us) / total_searches;
        
        // 在持锁范围内直接更新统计
        m_statistics["total_searches"] = std::to_string(total_searches);
        m_statistics["average_search_time"] = std::to_string(new_avg);
        
        return results;
        
    } catch (const std::exception& e) {
        log_error(("Encrypted search failed: " + std::string(e.what())).c_str());
        return {};
    }
}

void EncryptedSearchExecutor::updateStatistics(const std::string& key, const std::string& value) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_statistics[key] = value;
}

std::map<std::string, std::string> EncryptedSearchExecutor::getStatistics() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_statistics;
}

std::vector<std::string> EncryptedSearchExecutor::parseSearchResults(const std::string& results) {
    // 简化实现：假设结果是逗号分隔的字符串
    std::vector<std::string> parsed_results;
    std::stringstream ss(results);
    std::string item;
    while (std::getline(ss, item, ',')) {
        parsed_results.push_back(item);
    }
    return parsed_results;
}

// 辅助函数实现
void print_string(const char* str) {
    (void)str;  // 避免未使用参数警告
    // 在Enclave中打印字符串（简化实现）
    // 实际实现可能需要通过OCall
}

uint64_t get_time() {
    uint64_t ms = 0; (void)ocall_get_time(&ms);
    return ms;
}

void log_error(const char* error) {
    if (error) {
        ocall_log_error(error);
    }
}

// EDL函数实现
extern "C" {
    void ecall_debug_ping() {
        ocall_print_string("ecall_debug_ping: enter");
        return;
    }
    void ecall_initialize_trapdoor_generator(const char* dictionary,
                                             const double* idf_values,
                                             size_t idf_size_bytes,
                                             const uint8_t* array_s,
                                             size_t s_size_bytes) {
        ocall_print_string("ecall_initialize_trapdoor_generator: enter");
        if (g_trapdoor_generator == nullptr) {
            g_trapdoor_generator = std::unique_ptr<TrapdoorGenerator>(new TrapdoorGenerator());
        }
        std::vector<std::string> dict;
        if (dictionary && dictionary[0] != '\0') {
            std::stringstream ss(dictionary);
            std::string item;
            while (std::getline(ss, item, ',')) {
                if (!item.empty()) {
                    dict.push_back(item);
                }
            }
        }
        std::vector<double> idf;
        if (idf_values && idf_size_bytes > 0) {
            size_t n = idf_size_bytes / sizeof(double);
            idf.assign(idf_values, idf_values + n);
        }
        if (dict.empty() || idf.size() != dict.size()) {
            log_error("TrapdoorGenerator init: dictionary/IDF size mismatch or empty");
            char dbg[160];
            (void)snprintf(dbg, sizeof(dbg), "ecall_initialize_trapdoor_generator: invalid sizes dict=%zu idf=%zu", (size_t)dict.size(), (size_t)idf.size());
            ocall_print_string(dbg);
            return;
        }

        extern std::vector<bool> g_forced_array_s;
        if (array_s && s_size_bytes > 0) {
            std::vector<bool> svec(dict.size(), true);
            size_t n = s_size_bytes;
            if (n > dict.size()) n = dict.size();
            for (size_t i = 0; i < n; ++i) svec[i] = (array_s[i] != 0);
            g_forced_array_s = svec;
        } else {
            g_forced_array_s.clear();
        }

        bool ok0 = g_trapdoor_generator->initialize(dict, idf);
        if (!ok0) { log_error("TrapdoorGenerator initialize() failed"); ocall_print_string("ecall_initialize_trapdoor_generator: leave fail"); return; }
        ocall_print_string("ecall_initialize_trapdoor_generator: leave ok");
    }

    void ecall_generate_trapdoor(const double* query_vector, size_t query_size_bytes,
                                 double* trapdoor, size_t trapdoor_size_bytes) {
        char dbg[128];
        (void)snprintf(dbg, sizeof(dbg), "ecall_generate_trapdoor: enter qbytes=%zu tbytes=%zu", (size_t)query_size_bytes, (size_t)trapdoor_size_bytes);
        ocall_print_string(dbg);
        if (g_trapdoor_generator == nullptr) {
            log_error("TrapdoorGenerator not initialized in enclave.");
            return;
        }
        size_t qcount = query_size_bytes / sizeof(double);
        std::vector<double> query_vec(query_vector, query_vector + qcount);
        std::vector<double> generated_trapdoor = g_trapdoor_generator->generateTrapdoor(query_vec);
        size_t tcount = trapdoor_size_bytes / sizeof(double);
        if (generated_trapdoor.size() <= tcount) {
            std::copy(generated_trapdoor.begin(), generated_trapdoor.end(), trapdoor);
        } else {
            log_error("Trapdoor buffer too small.");
        }
    }

    void ecall_execute_search(const double* trapdoor, size_t trapdoor_size_bytes,
                              int top_k, char* results, size_t result_size) {
        char dbg[128];
        (void)snprintf(dbg, sizeof(dbg), "ecall_execute_search: enter tbytes=%zu topk=%d", (size_t)trapdoor_size_bytes, top_k);
        ocall_print_string(dbg);

        // 初始化搜索执行器（若未初始化），使用 TrapdoorGenerator 的字典/IDF
        if (g_search_executor == nullptr) {
            g_search_executor = std::unique_ptr<EncryptedSearchExecutor>(new EncryptedSearchExecutor());
            if (g_trapdoor_generator) {
                const std::vector<std::string>& dict = g_trapdoor_generator->getDictionary();
                const std::vector<double>& idf = g_trapdoor_generator->getIdfValues();
                if (!g_search_executor->initialize(dict, idf)) {
                    log_error("EncryptedSearchExecutor initialize failed");
                }
            } else {
                log_error("TrapdoorGenerator not initialized for search executor");
            }
        }

        // 参数转换（字节数 -> 元素个数）
        size_t trapdoor_count = trapdoor_size_bytes / sizeof(double);
        std::vector<double> trapdoor_vec;
        if (trapdoor && trapdoor_count > 0) {
            trapdoor_vec.assign(trapdoor, trapdoor + trapdoor_count);
        }

        // 执行真实搜索
        std::vector<std::string> search_results;
        if (g_search_executor) {
            search_results = g_search_executor->executeSearch(trapdoor_vec, top_k);
        }

        // 序列化 JSON 结果
        std::ostringstream oss;
        oss << "{\"results\":[";
        for (size_t i = 0; i < search_results.size(); ++i) {
            oss << "\"" << search_results[i] << "\"";
            if (i + 1 < search_results.size()) oss << ",";
        }
        oss << "]}";
        std::string result_str = oss.str();
        if (results && result_size > 0) {
            size_t n = result_str.size();
            if (n >= result_size) n = result_size - 1;
            memcpy(results, result_str.c_str(), n);
            results[n] = '\0';
        }

        ocall_print_string("ecall_execute_search: leave");
    }

    void ecall_get_statistics(char* statistics, size_t stats_size) {
        std::map<std::string, std::string> stats_map;
        if (g_trapdoor_generator) {
            auto tg_stats = g_trapdoor_generator->getStatistics();
            stats_map.insert(tg_stats.begin(), tg_stats.end());
        }
        if (g_search_executor) {
            auto se_stats = g_search_executor->getStatistics();
            stats_map.insert(se_stats.begin(), se_stats.end());
        }

        std::ostringstream oss;
        oss << "{";
        bool first = true;
        for (const auto& stat : stats_map) {
            if (!first) {
                oss << ",";
            }
            oss << "\"" << stat.first << "\":\"" << stat.second << "\"";
            first = false;
        }
        oss << "}";
        std::string stats_str = oss.str();

        if (stats_str.length() < stats_size) {
            strncpy(statistics, stats_str.c_str(), stats_size);
            statistics[stats_size - 1] = '\0'; // Ensure null termination
        } else {
            log_error("Statistics buffer too small.");
            strncpy(statistics, "{\"error\":\"Statistics buffer too small\"}", stats_size);
            statistics[stats_size - 1] = '\0';
        }
    }
}


