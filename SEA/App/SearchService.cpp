#include "SearchService.h"
#include "HttpServer.h"
#include "Enclave_u.h"
#include <iostream>
#include <sstream>
#include <fstream>
#include <algorithm>
#include <curl/curl.h>
#include <fstream>
#include <cmath>
#include <cstdlib>
#include <chrono>
#include <iomanip>

SearchService::SearchService() 
    : m_initialized(false), m_port(8081), m_enclave_id(0) {
    m_statistics["total_requests"] = "0";
    m_statistics["successful_requests"] = "0";
    m_statistics["failed_requests"] = "0";
    m_statistics["avg_trapdoor_us"] = "0";
    m_statistics["avg_search_us"] = "0";
    m_statistics["avg_decrypt_us"] = "0";
    m_statistics["last_trapdoor_us"] = "0";
    m_statistics["last_search_us"] = "0";
    m_statistics["last_auth_du_us"] = "0";
    m_statistics["last_decrypt_us"] = "0";
}

SearchService::~SearchService() {
    shutdown();
}

bool SearchService::initialize(const std::string& config_path) {
    loadConfig(config_path);
    
    std::lock_guard<std::mutex> lock(m_mutex);
    
    try {
        std::cerr << "[SEA][init] enter SearchService::initialize" << std::endl;
        // 初始化HTTP服务器
        m_http_server = std::unique_ptr<HttpServer>(new HttpServer());
        std::cerr << "[SEA][init] HttpServer created" << std::endl;
        
        // 设置请求处理器
        m_http_server->setSearchHandler([this](const std::string& request) {
            return handleSearchRequest(request);
        });
        
        m_http_server->setStatisticsHandler([this](const std::string& request) {
            (void)request;  // 避免未使用参数警告
            return handleStatisticsRequest();
        });
        
        // 不再在启动时强制拉取某个数据集的参数，而是延迟到第一次查询时按需初始化
        std::cerr << "[SEA][init] skip dict-idf fetch at startup, will lazy-init on first query" << std::endl;

        // 初始化Enclave
        std::cerr << "[SEA][init] before initializeEnclave()" << std::endl;
        if (!initializeEnclave()) {
            std::cerr << "[SEA][init] initializeEnclave() failed" << std::endl;
            std::cerr << "Failed to initialize Enclave" << std::endl;
            return false;
        }
        std::cerr << "[SEA][init] after initializeEnclave()" << std::endl;
        
        // 陷门生成器延迟初始化，等第一次查询时再按数据集初始化
        m_initialized = true;
        // 注意：当前持有 m_mutex，不能再调用 updateStatistics（内部也会加锁），否则自锁
        m_statistics["initialization_status"] = "initialized";
        m_statistics["trapdoor_generator_status"] = "not_initialized";

        // 确保在此处直接启动 HTTP 服务（即使上层 App 没有调用），监听 8082
        try {
            startHttpServer(8082);
        } catch (...) {}

        std::cout << "SearchService initialized successfully (trapdoor generator will lazy-init)" << std::endl;
        return true;
        
    } catch (const std::exception& e) {
        std::cerr << "SearchService initialization failed: " << e.what() << std::endl;
        return false;
    }
}

void SearchService::shutdown() {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    if (m_http_server) {
        m_http_server->stop();
        m_http_server.reset();
    }
    
    // 销毁Enclave
    destroyEnclave();
    
    m_initialized = false;
    // 同理：避免在持锁时再次加锁
    m_statistics["initialization_status"] = "shutdown";
}

bool SearchService::initializeTrapdoorGenerator(const std::vector<std::string>& dictionary,
                                              const std::vector<double>& idf_values) {
    // 允许在初始化阶段调用（Enclave 已创建即可）
    try {
        std::cerr << "[SEA][tg] initializeTrapdoorGenerator enter dict=" << dictionary.size()
                  << " idf=" << idf_values.size() << std::endl;

        std::ostringstream dict_ss;
        for (size_t i = 0; i < dictionary.size(); ++i) {
            if (i > 0) dict_ss << ",";
            dict_ss << dictionary[i];
        }
        std::string dict_str = dict_ss.str();
        const uint8_t* s_ptr = (m_array_s.empty() ? nullptr : m_array_s.data());
        size_t s_bytes = (m_array_s.empty() ? 0 : m_array_s.size());
        sgx_status_t status = ecall_initialize_trapdoor_generator(m_enclave_id,
                                                                  dict_str.c_str(),
                                                                  idf_values.data(),
                                                                  idf_values.size() * sizeof(double),
                                                                  s_ptr,
                                                                  s_bytes);
								  
        std::cerr << "[SEA][tg] ecall_initialize_trapdoor_generator status=" << status << std::endl;
        if (status != SGX_SUCCESS) {
            std::cerr << "Failed to initialize trapdoor generator in enclave" << std::endl;
            return false;
        }
        
        std::cerr << "[SEA][tg] initializeTrapdoorGenerator ok" << std::endl;
        // 注意：initialize() 持有 m_mutex，此处禁止再次加锁，直接写入统计
        m_statistics["trapdoor_generator_status"] = "initialized";
        return true;
        
    } catch (const std::exception& e) {
        std::cerr << "Failed to initialize trapdoor generator: " << e.what() << std::endl;
        return false;
    }
}

std::vector<double> SearchService::generateTrapdoor(const std::vector<double>& query_vector) {
    if (!m_initialized) {
        std::cerr << "SearchService not initialized" << std::endl;
        return {};
    }
    
    try {
        std::cerr << "[SEA][trapdoor] enter, qsize=" << query_vector.size() << std::endl;
        const size_t trapdoor_size = query_vector.size() * 2;  // 扩展后的向量大小
        std::vector<double> trapdoor(trapdoor_size);
        
        sgx_status_t status = ecall_generate_trapdoor(m_enclave_id, 
                                                     query_vector.data(), query_vector.size() * sizeof(double),
                                                     trapdoor.data(), trapdoor_size * sizeof(double));
        std::cerr << "[SEA][trapdoor] ecall_generate_trapdoor status=" << status << std::endl;
        if (status != SGX_SUCCESS) {
            std::cerr << "Failed to generate trapdoor in enclave" << std::endl;
            return {};
        }
        
        return trapdoor;
        
    } catch (const std::exception& e) {
        std::cerr << "Failed to generate trapdoor: " << e.what() << std::endl;
        return {};
    }
}

std::vector<std::string> SearchService::executeEncryptedSearch(const std::vector<double>& trapdoor, int top_k) {
    if (!m_initialized) {
        std::cerr << "SearchService not initialized" << std::endl;
        return {};
    }
    
    try {
        std::cerr << "[SEA][search] enter, tsize=" << trapdoor.size() << " top_k=" << top_k << std::endl;
        const size_t result_size = 4096;  // 结果缓冲区大小
        char result_buffer[result_size];
        
        sgx_status_t status = ecall_execute_search(m_enclave_id, 
                                                  trapdoor.data(), trapdoor.size() * sizeof(double),
                                                  top_k, result_buffer, result_size);
        std::cerr << "[SEA][search] ecall_execute_search status=" << status << std::endl;
        if (status != SGX_SUCCESS) {
            std::cerr << "Failed to execute search in enclave" << std::endl;
            return {};
        }
        
        // 解析JSON结果
        std::string result_str(result_buffer);
        std::vector<std::string> results;
        
        // 简化的JSON解析（实际项目中应使用JSON库）
        size_t start = result_str.find("\"results\":[");
        if (start != std::string::npos) {
            start = result_str.find("[", start) + 1;
            size_t end = result_str.find("]", start);
            if (end != std::string::npos) {
                std::string results_str = result_str.substr(start, end - start);
                std::istringstream iss(results_str);
                std::string item;
                while (std::getline(iss, item, ',')) {
                    // 移除引号和空格
                    item.erase(std::remove(item.begin(), item.end(), '"'), item.end());
                    item.erase(std::remove(item.begin(), item.end(), ' '), item.end());
                    if (!item.empty()) {
                        results.push_back(item);
                    }
                }
            }
        }
        
        return results;
        
    } catch (const std::exception& e) {
        std::cerr << "Failed to execute encrypted search: " << e.what() << std::endl;
        return {};
    }
}

std::map<std::string, std::string> SearchService::getStatistics() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    
    std::map<std::string, std::string> all_stats = m_statistics;
    // 附加：密钥 ARRAY_S 存储开销（MB）
    try {
        double smb = 0.0;
        if (!m_array_s.empty()) {
            smb = static_cast<double>(m_array_s.size()) / (1024.0 * 1024.0); // 1 字节/元素
        }
        all_stats["array_s_mb"] = std::to_string(smb);
    } catch (...) {}
    
    // 获取Enclave统计信息
    char stats_buffer[4096];
    std::cerr << "[SEA][stats] ecall_get_statistics enter" << std::endl;
    sgx_status_t status = ecall_get_statistics(m_enclave_id, stats_buffer, sizeof(stats_buffer));
    std::cerr << "[SEA][stats] ecall_get_statistics status=" << status << std::endl;
    if (status != SGX_SUCCESS) {
        std::cerr << "Failed to get statistics from enclave" << std::endl;
    }
    
    // 解析Enclave统计信息（简化实现）
    std::string stats_str(stats_buffer);
    // 这里可以添加JSON解析逻辑来合并Enclave统计信息
    
    return all_stats;
}

void SearchService::startHttpServer(int port) {
    // 即使初始化流程未完全标记，也允许启动 HTTP 以便外部联调
    m_port = port;
    if (m_http_server) {
        std::cerr << "[SEA][http] try start on port " << port << std::endl;
        m_http_server->start(port);
        std::cout << "HTTP server started on port " << port << std::endl;
    }
}

void SearchService::stopHttpServer() {
    if (m_http_server) {
        m_http_server->stop();
        std::cout << "HTTP server stopped" << std::endl;
    }
}

void SearchService::processClientRequest(const std::string& request) {
    (void)request;  // 避免未使用参数警告
    // 处理客户端请求的逻辑
}

std::string SearchService::handleSearchRequest(const std::string& request) {
    (void)request;  // 避免未使用参数警告
    updateStatistics("total_requests", 
                    std::to_string(std::stoi(m_statistics["total_requests"]) + 1));

    // 1) 从客户端请求中解析 keywords & top_k
    std::istringstream iss(request);
    std::string line;
    std::string method, path, version;
    if (std::getline(iss, line)) {
        std::istringstream ls(line);
        ls >> method >> path >> version;
    }
    std::string query;
    size_t qpos = path.find('?');
    if (qpos != std::string::npos) query = path.substr(qpos + 1);
    // 解析 query 到 map
    std::map<std::string, std::string> qmap;
    if (!query.empty()) {
        std::istringstream qss(query);
        std::string pair;
        while (std::getline(qss, pair, '&')) {
            size_t eq = pair.find('=');
            if (eq != std::string::npos) {
                qmap[pair.substr(0, eq)] = pair.substr(eq + 1);
            }
        }
    }
    // 在 DU 发起搜索前：向 VER 进行 DU 鉴权（如果传入 do_id 与 du_id）
    if (qmap.find("do_id") != qmap.end() && qmap.find("du_id") != qmap.end()) {
        std::string doid = qmap["do_id"], duid = qmap["du_id"];
        // 通过 libcurl 调用 VER
        std::string ver_url = std::string("http://") + m_ver_host + ":" + std::to_string(m_ver_port) + "/verify-du?do_id=" + doid + "&du_id=" + duid;
        CURL* curlv = curl_easy_init();
        std::string ver_resp;
        if (curlv) {
            curl_easy_setopt(curlv, CURLOPT_URL, ver_url.c_str());
            curl_easy_setopt(curlv, CURLOPT_WRITEFUNCTION, &SearchService::curlWriteCallback);
            curl_easy_setopt(curlv, CURLOPT_WRITEDATA, &ver_resp);
            curl_easy_setopt(curlv, CURLOPT_TIMEOUT_MS, 3000L);
            (void)curl_easy_perform(curlv);
            curl_easy_cleanup(curlv);
            // 朴素解析 verify_us 与 ok
            long auth_us = 0;
            bool ok = false;
            size_t okp = ver_resp.find("\"ok\":"); if (okp != std::string::npos) { size_t t = ver_resp.find("true", okp); ok = (t != std::string::npos); size_t f = ver_resp.find("false", okp); if (f != std::string::npos && (t==std::string::npos || f < t)) ok = false; }
            size_t up = ver_resp.find("\"verify_us\":"); if (up != std::string::npos) { size_t b = up + 12; while (b<ver_resp.size() && (ver_resp[b]==' '||ver_resp[b]==':')) ++b; size_t e=b; while (e<ver_resp.size() && isdigit(ver_resp[e])) ++e; try { auth_us = std::stol(ver_resp.substr(b, e-b)); } catch(...) {} }
            if (auth_us > 0) updateStatistics("last_auth_du_us", std::to_string(auth_us));
            if (!ok) {
                updateStatistics("failed_requests", std::to_string(std::stoi(m_statistics["failed_requests"]) + 1));
                return std::string("{\"success\":false,\"message\":\"verify-du failed\"}");
            }
        }
    }

    // 新增：按请求选择数据集（懒加载模式）
    if (qmap.find("dataset_id") != qmap.end()) {
        std::string dsid = qmap["dataset_id"];
        if (dsid != m_active_dataset_id) {
            // 切换数据集：重新拉取参数并重新初始化陷门生成器
            m_active_dataset_id = dsid;
            std::cerr << "[SEA][lazy] switching to dataset=" << dsid << ", fetching dict/idf..." << std::endl;
            if (!fetchStoDictIdf()) {
                updateStatistics("failed_requests", std::to_string(std::stoi(m_statistics["failed_requests"]) + 1));
                return std::string("{\"success\":false,\"message\":\"fetch dict/idf failed for dataset\"}");
            }
            // 重新初始化陷门生成器
            if (!initializeTrapdoorGenerator(m_dictionary, m_idf)) {
                updateStatistics("failed_requests", std::to_string(std::stoi(m_statistics["failed_requests"]) + 1));
                return std::string("{\"success\":false,\"message\":\"re-init trapdoor generator failed\"}");
            }
            std::cerr << "[SEA][lazy] dataset switched and trapdoor generator re-initialized" << std::endl;
        }
    } else if (m_active_dataset_id.empty() || m_dictionary.empty()) {
        // 首次查询且未指定数据集：使用默认数据集（空字符串表示默认）
        std::cerr << "[SEA][lazy] first query without dataset_id, using default dataset" << std::endl;
        if (!fetchStoDictIdf()) {
            updateStatistics("failed_requests", std::to_string(std::stoi(m_statistics["failed_requests"]) + 1));
            return std::string("{\"success\":false,\"message\":\"fetch dict/idf failed for default dataset\"}");
        }
        if (!initializeTrapdoorGenerator(m_dictionary, m_idf)) {
            updateStatistics("failed_requests", std::to_string(std::stoi(m_statistics["failed_requests"]) + 1));
            return std::string("{\"success\":false,\"message\":\"init trapdoor generator failed\"}");
        }
        std::cerr << "[SEA][lazy] trapdoor generator initialized for default dataset" << std::endl;
    }

    // 2) 获取 STO 侧字典/IDF（可选：此处略过，直接由 STO 维护）；SEA 侧生成陷门
    // 简化：从 keywords 维度推断陷门长度为 2*keyword_count 不现实，因此此处采用 ECALL 以 keywords 数量为维度直接生成陷门，
    // 然后将陷门以逗号分隔的 double 传给 STO /search-encrypted

    // 构造严格对齐的查询向量：长度 m_dim，按字典位置赋权为 IDF，缺词 0，并 L2 归一化
    std::vector<double> qvec;
    qvec.assign(m_dim, 0.0);
    if (qmap.find("keywords") != qmap.end() && m_dim > 0 && !m_idf.empty() && !m_word_to_index.empty()) {
        std::string kws = qmap["keywords"];
        std::istringstream ks(kws);
        std::string kw;
        double norm2 = 0.0;
        while (std::getline(ks, kw, ',')) {
            auto it = m_word_to_index.find(kw);
            if (it != m_word_to_index.end()) {
                int idx = it->second;
                double w = (idx < (int)m_idf.size()) ? m_idf[idx] : 0.0;
                qvec[idx] = w;
                norm2 += w * w;
            }
        }
        if (norm2 > 0) {
            double norm = std::sqrt(norm2);
            for (int i = 0; i < m_dim; ++i) qvec[i] /= norm;
        }
    }
    int top_k = 10;
    if (qmap.find("top_k") != qmap.end()) { try { top_k = std::stoi(qmap["top_k"]); } catch (...) {} }

    // ECALL 生成陷门（计时）
    const size_t trapdoor_size = qvec.size() * 2;
    std::vector<double> trapdoor(trapdoor_size);
    // 令牌（陷门）存储开销：由扩维后的长度 * sizeof(double) 得到（字节）
    long long token_bytes = 0;
    double token_mb = 0.0;
    long trapdoor_us = 0;
    if (!qvec.empty()) {
        auto td_t0 = std::chrono::steady_clock::now();
        sgx_status_t status = ecall_generate_trapdoor(m_enclave_id, 
                                                     qvec.data(), qvec.size() * sizeof(double),
                                                     trapdoor.data(), trapdoor_size * sizeof(double));
        if (status != SGX_SUCCESS) {
            updateStatistics("failed_requests", std::to_string(std::stoi(m_statistics["failed_requests"]) + 1));
            return std::string("{\"success\":false,\"message\":\"trapdoor generation failed\"}");
        }
        if (!trapdoor.empty()) {
            std::cerr << "[SEA][trapdoor] sample=";
            size_t sample = std::min<size_t>(10, trapdoor.size());
            for (size_t i = 0; i < sample; ++i) {
                if (i) std::cerr << ",";
                std::cerr << trapdoor[i];
            }
            std::cerr << std::endl;
        }
        auto td_t1 = std::chrono::steady_clock::now();
        trapdoor_us = (long)std::chrono::duration_cast<std::chrono::microseconds>(td_t1 - td_t0).count();
        // 切换为：优先采用 Enclave 内部计时（duration_us）作为令牌生成时间
        char stats_buf[1024] = {0};
        if (ecall_get_statistics(m_enclave_id, stats_buf, sizeof(stats_buf)) == SGX_SUCCESS) {
            std::string s(stats_buf);
            size_t k = s.find("\"last_trapdoor_us\":\"");
            if (k != std::string::npos) {
                k += 21;
                size_t e = k;
                while (e < s.size() && isdigit(s[e])) ++e;
                try { long v = std::stol(s.substr(k, e - k)); updateStatistics("last_trapdoor_us", std::to_string(v)); } catch(...) {}
            } else {
                // 回退：若未找到则使用外层计时
                updateStatistics("last_trapdoor_us", std::to_string(trapdoor_us));
            }
        } else {
            updateStatistics("last_trapdoor_us", std::to_string(trapdoor_us));
        }
        try {
            long cnt = std::stol(m_statistics["total_requests"]); if (cnt<=0) cnt=1;
            double prev = std::stod(m_statistics["avg_trapdoor_us"]);
            double avg = (prev * (cnt - 1) + trapdoor_us) / cnt;
            updateStatistics("avg_trapdoor_us", std::to_string(avg));
        } catch(...) {}
        // 计算并缓存本次令牌开销
        token_bytes = (long long)(trapdoor.size() * sizeof(double));
        token_mb = (double)token_bytes / (1024.0 * 1024.0);
    }

    // 3) 调用 STO /search-encrypted（拆分为：marshal_us + sto_exec_us，不计网络时延）
    std::ostringstream td;
    for (size_t i = 0; i < trapdoor.size(); ++i) {
        if (i) td << ",";
        td << trapdoor[i];
    }
    std::string sto_url = std::string("http://") + m_sto_host + ":" + std::to_string(m_sto_port) + "/search-encrypted";
    CURL* curl = curl_easy_init();
    std::string sto_response;
    long search_us = 0;        
    long marshal_us = 0;       
    long sto_exec_us = 0;      
    if (curl) {
        auto m0 = std::chrono::steady_clock::now();
        std::string body = std::string("trapdoor=") + td.str() + "&top_k=" + std::to_string(top_k);
        if (!m_active_dataset_id.empty()) {
            body += "&dataset_id=" + m_active_dataset_id;
        }
        struct curl_slist* headers = nullptr;
        headers = curl_slist_append(headers, "Content-Type: application/x-www-form-urlencoded");
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_URL, sto_url.c_str());
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, body.size());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &SearchService::curlWriteCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sto_response);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 5000L);
        auto m1 = std::chrono::steady_clock::now();
        marshal_us = (long)std::chrono::duration_cast<std::chrono::microseconds>(m1 - m0).count();
        auto se_t0 = std::chrono::steady_clock::now();
        (void)curl_easy_perform(curl);
        auto se_t1 = std::chrono::steady_clock::now();
        // 解析 STO 返回的纯服务器执行时间 metrics.search_us（若存在）
        size_t k = sto_response.find("\"search_us\":");
        if (k != std::string::npos) {
            size_t b = k + 12;
            while (b < sto_response.size() && (sto_response[b]==' '||sto_response[b]==':')) ++b;
            size_t e = b; while (e < sto_response.size() && isdigit(sto_response[e])) ++e;
            try { sto_exec_us = std::stol(sto_response.substr(b, e-b)); } catch(...) { sto_exec_us = 0; }
        }
        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
    }
    if (sto_response.empty()) {
        updateStatistics("failed_requests", std::to_string(std::stoi(m_statistics["failed_requests"]) + 1));
        return std::string("{\"success\":false,\"message\":\"encrypted search failed\"}");
    }
    // 4) 解析 STO 返回的加密ID（交替为 [filepath, score, filepath, score, ...]）
    std::vector<std::string> doc_ids;
    std::vector<std::pair<std::string,std::string>> sto_hits;
    {
        size_t start = sto_response.find("\"data\":");
        if (start != std::string::npos) {
            size_t arr_start = sto_response.find("[", start);
            size_t arr_end = sto_response.find("]", arr_start);
            if (arr_start != std::string::npos && arr_end != std::string::npos) {
                std::string arr = sto_response.substr(arr_start+1, arr_end-arr_start-1);
                std::istringstream iss(arr);
                std::string item; size_t idx = 0; std::string lastPath;
                while (std::getline(iss, item, ',')) {
                    item.erase(std::remove(item.begin(), item.end(), '"'), item.end());
                    item.erase(std::remove(item.begin(), item.end(), ' '), item.end());
                    if (!item.empty()) {
                        if ((idx % 2) == 0) {
                            lastPath = item;
                            std::string id = item;
                            size_t p = id.find_last_of("/");
                            if (p != std::string::npos && p + 1 < id.size()) id = id.substr(p + 1);
                            doc_ids.push_back(id);
                        } else {
                            sto_hits.emplace_back(std::make_pair(lastPath, item));
                        }
                        idx++;
                    }
                }
            }
        }
    }
    if (doc_ids.empty()) {
        updateStatistics("successful_requests", 
                        std::to_string(std::stoi(m_statistics["successful_requests"]) + 1));
        return std::string("{\"success\":true,\"message\":\"检索完成-没有命中文档\",\"data\":[]}");
    }
    // 更新搜索时间统计：仅使用“STO 服务器端纯执行耗时”（不含网络/陷门/封装）
    if (sto_exec_us < 0) sto_exec_us = 0;
    updateStatistics("last_search_us", std::to_string(sto_exec_us));       // 搜索时间=STO纯执行
    updateStatistics("last_sto_exec_us", std::to_string(sto_exec_us));     // 保留单独字段
    updateStatistics("last_marshal_us", std::to_string(marshal_us));       // 作为参考
    try {
        long cnt = std::stol(m_statistics["total_requests"]); if (cnt<=0) cnt=1;
        double prev = std::stod(m_statistics["avg_search_us"]);
        double avg = (prev * (cnt - 1) + (double)sto_exec_us) / cnt;
        updateStatistics("avg_search_us", std::to_string(avg));
    } catch(...) {}

    // 5) 调用 DEC /batch-decrypt 自动解密
    std::ostringstream dec_url_ss;
    dec_url_ss << "http://" << m_dec_host << ":" << m_dec_port << "/batch-decrypt";
    std::string dec_url = dec_url_ss.str();
    CURL* curl2 = curl_easy_init();
    std::string dec_response;
    long decrypt_us = 0;
    if (curl2) {
        auto parse_dec_server_us = [&](const std::string& s)->long{
            // 朴素提取 metrics.decrypt_us
            size_t k = s.find("\"decrypt_us\":");
            if (k == std::string::npos) return 0;
            size_t b = k + 12;
            while (b < s.size() && (s[b]==' '||s[b]==':')) ++b;
            size_t e = b;
            while (e < s.size() && isdigit(s[e])) ++e;
            try { return std::stol(s.substr(b, e-b)); } catch (...) { return 0; }
        };
        std::ostringstream dec_json;
        dec_json << "{\"doc_ids\": [";
        for (size_t i = 0; i < doc_ids.size(); ++i) {
            if (i > 0) dec_json << ",";
            dec_json << '\"' << doc_ids[i] << '\"';
        }
        dec_json << "], \"encrypted_contents\": [";
        for (size_t i = 0; i < doc_ids.size(); ++i) {
            if (i > 0) dec_json << ",";
            dec_json << "\"\""; // 让DEC根据id自动找文件
        }
        dec_json << "]}";
        struct curl_slist* headers2 = nullptr;
        headers2 = curl_slist_append(headers2, "Content-Type: application/json");
        curl_easy_setopt(curl2, CURLOPT_HTTPHEADER, headers2);
        curl_easy_setopt(curl2, CURLOPT_URL, dec_url.c_str());
        curl_easy_setopt(curl2, CURLOPT_POST, 1L);
        std::string dec_body = dec_json.str();
        curl_easy_setopt(curl2, CURLOPT_POSTFIELDS, dec_body.c_str());
        curl_easy_setopt(curl2, CURLOPT_POSTFIELDSIZE, dec_body.size());
        curl_easy_setopt(curl2, CURLOPT_WRITEFUNCTION, &SearchService::curlWriteCallback);
        curl_easy_setopt(curl2, CURLOPT_WRITEDATA, &dec_response);
        curl_easy_setopt(curl2, CURLOPT_TIMEOUT_MS, 10000L);
        auto de_t0 = std::chrono::steady_clock::now();
        (void)curl_easy_perform(curl2);
        auto de_t1 = std::chrono::steady_clock::now();
        // 优先使用服务端返回的纯计算耗时；若无，则退回到往返时间
        long server_us = parse_dec_server_us(dec_response);
        if (server_us > 0) {
            decrypt_us = server_us;
        } else {
        decrypt_us = (long)std::chrono::duration_cast<std::chrono::microseconds>(de_t1 - de_t0).count();
        }
        curl_slist_free_all(headers2);
        curl_easy_cleanup(curl2);
    }
    if (dec_response.empty()) {
        updateStatistics("failed_requests", std::to_string(std::stoi(m_statistics["failed_requests"]) + 1));
        return std::string("{\"success\":false,\"message\":\"解密请求失败\"}");
    }
    updateStatistics("successful_requests", 
                    std::to_string(std::stoi(m_statistics["successful_requests"]) + 1));

    // 统计解密时间
    if (decrypt_us > 0) {
        updateStatistics("last_decrypt_us", std::to_string(decrypt_us));
        try {
            long cnt = std::stol(m_statistics["total_requests"]); if (cnt<=0) cnt=1;
            double prev = std::stod(m_statistics["avg_decrypt_us"]);
            double avg = (prev * (cnt - 1) + decrypt_us) / cnt;
            updateStatistics("avg_decrypt_us", std::to_string(avg));
        } catch(...) {}
    }

    // 将 sto_hits 与 metrics 合并进 DEC 返回：...,"sto_hits":[{path,score},...],"metrics":{"trapdoor_us":X,"marshal_us":M,"sto_exec_us":S,"search_us":Y,"decrypt_us":Z}
    if (!dec_response.empty() && dec_response.back() == '}') {
        std::ostringstream m;
            long last_td = 0, last_sum = 0, last_de = 0, last_auth_du = 0, last_sto = 0, last_marshal = 0;
        try { last_td = std::stol(m_statistics["last_trapdoor_us"]); } catch(...) {}
        try { last_sum = std::stol(m_statistics["last_search_us"]); } catch(...) {}
        try { last_sto = std::stol(m_statistics["last_sto_exec_us"]); } catch(...) {}
        try { last_marshal = std::stol(m_statistics["last_marshal_us"]); } catch(...) {}
        try { last_de = std::stol(m_statistics["last_decrypt_us"]); } catch(...) {}
            try { last_auth_du = std::stol(m_statistics["last_auth_du_us"]); } catch(...) {}
        std::ostringstream hits; hits << "["; for (size_t i=0;i<sto_hits.size();++i){ if(i) hits << ","; hits << "{\"path\":\"" << sto_hits[i].first << "\",\"score\":\"" << sto_hits[i].second << "\"}"; } hits << "]";
        m << dec_response.substr(0, dec_response.size()-1)
          << ",\"sto_hits\":" << hits.str()
          << ",\"metrics\":{\"trapdoor_us\":" << last_td
          << ",\"marshal_us\":" << last_marshal
          << ",\"sto_exec_us\":" << last_sto
          << ",\"search_us\":" << last_sto
              << ",\"decrypt_us\":" << last_de
              << ",\"token_bytes\":" << token_bytes
              << ",\"token_mb\":" << std::fixed << std::setprecision(6) << token_mb
              << ",\"auth_du_us\":" << last_auth_du << "}}";
        return m.str();
    }
    return dec_response;
}

bool SearchService::fetchStoDictIdf() {
    // 直接请求 STO /dict-idf（支持 dataset_id）
    std::string url = std::string("http://") + m_sto_host + ":" + std::to_string(m_sto_port) + "/dict-idf";
    if (!m_active_dataset_id.empty()) {
        url += std::string("?dataset_id=") + m_active_dataset_id;
    }
    std::cerr << "[SEA][cfg] fetchStoDictIdf url=" << url << std::endl;
    CURL* curl = curl_easy_init();
    if (!curl) { std::cerr << "[SEA][cfg] curl init failed" << std::endl; return false; }
    std::string resp; char errbuf[CURL_ERROR_SIZE] = {0};
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &SearchService::curlWriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &resp);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 5000L);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errbuf);
    CURLcode rc = curl_easy_perform(curl);
    if (rc != CURLE_OK) {
        std::cerr << "[SEA][cfg] curl error rc=" << rc << " msg=" << (errbuf[0]?errbuf:curl_easy_strerror(rc)) << std::endl;
    }
    curl_easy_cleanup(curl);
    if (rc != CURLE_OK || resp.empty()) { std::cerr << "[SEA][cfg] empty resp or error" << std::endl; return false; }
    std::cerr << "[SEA][cfg] dict-idf resp prefix=" << resp.substr(0, 120) << "..." << std::endl;

    // 解析 JSON（简化解析，提取 dim/dictionary/idf）
    int dim=0; std::vector<std::string> dict; std::vector<double> idf; std::vector<uint8_t> array_s;
    if (!parseStoDictIdfJson(resp, dim, dict, idf, array_s)) return false;
    if (dim <= 0 || dict.size() != (size_t)dim || idf.size() != (size_t)dim) return false;
    m_dim = dim; m_dictionary = dict; m_idf = idf;
    if (!array_s.empty() && array_s.size() == (size_t)m_dim) {
        m_array_s = std::move(array_s);
    } else {
        // 尝试从配置文件加载 S 文件（可选）
        if (!m_s_file.empty()) {
            std::vector<uint8_t> s_from_file;
            if (loadArraySFromFile(m_s_file, m_dim, s_from_file)) {
                m_array_s = std::move(s_from_file);
            } else {
                m_array_s.clear();
            }
        } else {
            m_array_s.clear();
        }
    }
    m_word_to_index.clear();
    for (int i = 0; i < m_dim; ++i) m_word_to_index[m_dictionary[i]] = i;
    return true;
}
bool SearchService::loadArraySFromFile(const std::string& path, int expected_dim, std::vector<uint8_t>& out) {
    std::ifstream fin(path);
    if (!fin.is_open()) return false;
    std::string line; std::getline(fin, line);
    fin.close();
    if (line.empty()) return false;
    std::vector<uint8_t> v;
    // 允许两种格式："0110..." 或 以逗号分隔的 0,1,...
    bool has_comma = (line.find(',') != std::string::npos);
    if (has_comma) {
        std::istringstream iss(line); std::string bit;
        while (std::getline(iss, bit, ',')) {
            try { int b = std::stoi(bit); v.push_back((uint8_t)(b ? 1 : 0)); } catch(...) {}
        }
    } else {
        for (char c : line) if (c=='0' || c=='1') v.push_back((uint8_t)(c=='1'));
    }
    if ((int)v.size() != expected_dim) return false;
    out = std::move(v);
    return true;
}

bool SearchService::parseStoDictIdfJson(const std::string& json,
                                        int& dim,
                                        std::vector<std::string>& dict,
                                        std::vector<double>& idf,
                                        std::vector<uint8_t>& array_s) {
    // 兼容 StorageApi::createJsonResponse 外层包装：{"success":...,"message":"...","data":...}
    size_t dpos = json.find("\"data\":");
    std::string body = (dpos != std::string::npos) ? json.substr(dpos + 7) : json;
    // 提取 dim
    size_t kdim = body.find("\"dim\":"); if (kdim == std::string::npos) { std::cerr << "[SEA][cfg] no dim in resp" << std::endl; return false; }
    size_t start_num = kdim + 6; // after "dim":
    while (start_num < body.size() && (body[start_num] == ' ' || body[start_num] == '"' || body[start_num] == ':')) start_num++;
    size_t comma = body.find_first_of(",}", start_num); if (comma == std::string::npos) { std::cerr << "[SEA][cfg] dim parse fail" << std::endl; return false; }
    dim = std::stoi(body.substr(start_num, comma - start_num));
    // 提取 dictionary 数组
    size_t kdict = body.find("\"dictionary\":["); if (kdict == std::string::npos) return false;
    size_t dstart = body.find('[', kdict); size_t dend = body.find(']', dstart); if (dstart==std::string::npos||dend==std::string::npos) return false;
    std::string darr = body.substr(dstart+1, dend-dstart-1);
    dict.clear();
    {
        std::istringstream iss(darr); std::string item;
        while (std::getline(iss, item, ',')) {
            // 去引号
            item.erase(std::remove(item.begin(), item.end(), '"'), item.end());
            if (!item.empty()) dict.push_back(item);
        }
    }
    // 提取 idf 数组
    size_t kidf = body.find("\"idf\":["); if (kidf == std::string::npos) return false;
    size_t istart = body.find('[', kidf); size_t iend = body.find(']', istart); if (istart==std::string::npos||iend==std::string::npos) return false;
    std::string iarr = body.substr(istart+1, iend-istart-1);
    idf.clear();
    {
        std::istringstream iss(iarr); std::string num;
        while (std::getline(iss, num, ',')) {
            try { idf.push_back(std::stod(num)); } catch(...) {}
        }
    }
    // 可选：提取 array_s，支持两种形式：
    //  a) 数组: "array_s":[0,1,1,0,...] 
    //  b) 字符串: "array_s":"0110..." （以0/1字符表示）
    array_s.clear();
    size_t ksarr = body.find("\"array_s\":");
    if (ksarr != std::string::npos) {
        size_t next_bracket = body.find('[', ksarr);
        size_t next_quote = body.find('"', ksarr+10);
        if (next_bracket != std::string::npos && (next_quote == std::string::npos || next_bracket < next_quote)) {
            // 数组形式
            size_t sstart = next_bracket; size_t send = body.find(']', sstart);
            if (send != std::string::npos) {
                std::string sarr = body.substr(sstart+1, send - sstart - 1);
                std::istringstream iss(sarr); std::string bit;
                while (std::getline(iss, bit, ',')) {
                    try { int v = std::stoi(bit); array_s.push_back((uint8_t)(v ? 1 : 0)); } catch(...) {}
                }
            }
        } else if (next_quote != std::string::npos) {
            // 字符串形式
            size_t qstart = body.find('"', ksarr);
            size_t qend = (qstart==std::string::npos)?std::string::npos:body.find('"', qstart+1);
            if (qstart != std::string::npos && qend != std::string::npos && qend > qstart+1) {
                std::string sstr = body.substr(qstart+1, qend - qstart - 1);
                for (char c : sstr) if (c=='0' || c=='1') array_s.push_back((uint8_t)(c=='1'));
            }
        }
    }
    return true;
}

std::string SearchService::handleStatisticsRequest() {
    auto stats = getStatistics();
    
    std::ostringstream response;
    response << "{\"statistics\":{";
    bool first = true;
    for (const auto& stat : stats) {
        if (!first) response << ",";
        response << "\"" << stat.first << "\":\"" << stat.second << "\"";
        first = false;
    }
    response << "}}";
    
    return response.str();
}

void SearchService::updateStatistics(const std::string& key, const std::string& value) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_statistics[key] = value;
}

bool SearchService::loadConfig(const std::string& config_path) {
    const char* path = config_path.empty() ? "config.ini" : config_path.c_str();
    std::ifstream file(path);
    if (!file.is_open()) return false;
    std::string line;
    auto trim = [](const std::string& s)->std::string{
        size_t b = 0, e = s.size();
        while (b < e && (s[b]==' '||s[b]=='\t'||s[b]=='\r'||s[b]=='\n')) ++b;
        while (e > b && (s[e-1]==' '||s[e-1]=='\t'||s[e-1]=='\r'||s[e-1]=='\n')) --e;
        return s.substr(b, e-b);
    };
    while (std::getline(file, line)) {
        if (line.rfind("sto_host=", 0) == 0) {
            m_sto_host = trim(line.substr(9));
        } else if (line.rfind("sto_port=", 0) == 0) {
            std::string v = trim(line.substr(9));
            try { m_sto_port = std::stoi(v); } catch (...) {}
        } else if (line.rfind("ver_host=", 0) == 0) {
            m_ver_host = trim(line.substr(9));
        } else if (line.rfind("ver_port=", 0) == 0) {
            std::string v = trim(line.substr(9));
            try { m_ver_port = std::stoi(v); } catch (...) {}
        } else if (line.rfind("s_file=", 0) == 0) {
            m_s_file = trim(line.substr(7));
        } else if (line.rfind("dec_host=", 0) == 0) {
            m_dec_host = trim(line.substr(9));
        } else if (line.rfind("dec_port=", 0) == 0) {
            std::string v = trim(line.substr(9));
            try { m_dec_port = std::stoi(v); } catch (...) {}
        }
    }
    return true;
}

size_t SearchService::curlWriteCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
    std::string* out = reinterpret_cast<std::string*>(userdata);
    out->append(ptr, size * nmemb);
    return size * nmemb;
}

std::string SearchService::proxyStoSearch(const std::string& raw_request) {
    // 从原始请求行提取路径与查询串
    std::istringstream iss(raw_request);
    std::string line;
    if (!std::getline(iss, line)) return "";
    std::istringstream ls(line);
    std::string method, path, version;
    if (!(ls >> method >> path >> version)) return "";
    std::string url = "http://" + m_sto_host + ":" + std::to_string(m_sto_port) + "/search";
    size_t qpos = path.find('?');
    if (qpos != std::string::npos) {
        url += path.substr(qpos);
    }

    CURL* curl = curl_easy_init();
    if (!curl) return "";
    std::string response;
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    if (method == "POST") curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &SearchService::curlWriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 5000L);
    CURLcode rc = curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    if (rc != CURLE_OK) return "";
    return response;
}

bool SearchService::initializeEnclave() {
    const char* target = "./enclave.signed.so";
    std::cerr << "[SEA][init] sgx_create_enclave target=" << target
              << " LD_LIBRARY_PATH=" << (std::getenv("LD_LIBRARY_PATH") ? std::getenv("LD_LIBRARY_PATH") : "")
              << std::endl;
    sgx_status_t status = sgx_create_enclave(target, SGX_DEBUG_FLAG, NULL, NULL, &m_enclave_id, NULL);
    std::cerr << "[SEA][init] sgx_create_enclave status=" << status
              << " eid=" << (unsigned long long)m_enclave_id << std::endl;
    if (status != SGX_SUCCESS) {
        std::cerr << "Failed to create enclave: " << status << std::endl;
        return false;
    }
    return true;
}

void SearchService::destroyEnclave() {
    if (m_enclave_id != 0) {
        sgx_destroy_enclave(m_enclave_id);
        m_enclave_id = 0;
    }
}

