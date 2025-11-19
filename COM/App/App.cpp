#include "App.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <chrono>
#include <algorithm>
#include <cstring>
#include <ctime>
#include <cmath>
#include <csignal>
#include "HttpServer.h"
#include <sys/stat.h>
#include <cstdlib>
#include <iomanip>

// 全局变量
ComputationService* g_computation_service = nullptr;
// 信号处理
void signalHandler(int signal) {
    if (g_computation_service) {
        std::cout << "Received signal " << signal << ", shutting down..." << std::endl;
        g_computation_service->stop();
    }
}

ComputationService::ComputationService() 
    : m_enclave_id(0)
    , m_enclave_created(false)
    , m_running(false)
    , m_port(8004)
    , m_host("0.0.0.0")
    , m_max_connections(100)
{
    // 初始化统计信息
    m_statistics["total_computations"] = "0";
    m_statistics["successful_computations"] = "0";
    m_statistics["failed_computations"] = "0";
    m_statistics["average_computation_time"] = "0";
    m_statistics["enclave_status"] = "not_created";
    m_statistics["supported_types"] = "10";
}

ComputationService::~ComputationService() {
    stop();
    destroyEnclave();
}

bool ComputationService::initialize(const std::string& config_path) {
    std::cout << "Initializing COM Computation Service..." << std::endl;
    
    m_config_path = config_path;
    
    // 加载配置
    if (!loadConfiguration()) {
        std::cerr << "Failed to load configuration" << std::endl;
        return false;
    }
    
    // 创建Enclave
    if (!createEnclave()) {
        std::cerr << "Failed to create enclave" << std::endl;
        return false;
    }
    
    updateStatistics("enclave_status", "created");
    std::cout << "COM Computation Service initialized successfully" << std::endl;

    // 启动 HTTP（供网页直接访问），默认 8012
    startHttp(8012, "0.0.0.0");

    // 预加载默认 CSV（无需网页上传）：使用 COM 内部 diabetic.csv（带多路径回退）
    auto try_paths = std::vector<std::string>{
        "diabetic.csv",
        "data/diabetic.csv",
        "./COM/diabetic.csv"
    };
    bool pre_ok = false;
    std::string used;
    for (const auto& p : try_paths) {
        std::ifstream f(p);
        if (f.good()) {
            if (loadCsvDatasetDefault("diabetic", p)) { pre_ok = true; used = p; break; }
        }
    }
    if (pre_ok) std::cout << "[COM] Preloaded default dataset 'diabetic' from " << used << std::endl;
    else std::cerr << "[COM] Warning: failed to preload default dataset 'diabetic'. Tried: diabetic.csv, data/diabetic.csv, ./COM/diabetic.csv, diabetic_data.csv, data/diabetic_data.csv, ./COM/diabetic_data.csv" << std::endl;
    return true;
}

bool ComputationService::start() {
    if (m_running) {
        std::cout << "Service is already running" << std::endl;
        return true;
    }
    
    std::cout << "Starting COM Computation Service on " << m_host << ":" << m_port << std::endl;
    
    m_running = true;
    m_service_thread = std::thread(&ComputationService::serviceLoop, this);
    
    updateStatistics("service_status", "running");
    std::cout << "COM Computation Service started successfully" << std::endl;
    return true;
}

void ComputationService::stop() {
    if (!m_running) {
        return;
    }
    
    std::cout << "Stopping COM Computation Service..." << std::endl;
    
    m_running = false;
    m_cv.notify_all();
    
    if (m_service_thread.joinable()) {
        m_service_thread.join();
    }
    
    updateStatistics("service_status", "stopped");
    std::cout << "COM Computation Service stopped" << std::endl;
}

ComputationResult ComputationService::executeComputation(
    const std::string& document_id,
    const std::string& document_content,
    ComputationType computation_type,
    const std::map<std::string, std::string>& parameters) {
    
    auto start_time = std::chrono::high_resolution_clock::now();
    
    try {
        if (!m_enclave_created) {
            throw std::runtime_error("Enclave not created");
        }
        
        // 准备参数
        std::string params_str;
        for (const auto& param : parameters) {
            params_str += param.first + "=" + param.second + ";";
        }
        
        // 调用Enclave执行计算
        const size_t result_buffer_size = 4096;  // 4KB缓冲区
        char result_buffer[result_buffer_size];
        memset(result_buffer, 0, result_buffer_size);
        double accuracy = 0.0;
        double confidence = 0.0;
        
        sgx_status_t status = execute_computation(m_enclave_id,
                                                document_id.c_str(), document_id.length(),
                                                document_content.c_str(), document_content.length(),
                                                static_cast<int>(computation_type),
                                                params_str.c_str(), params_str.length(),
                                                result_buffer, result_buffer_size,
                                                &accuracy, &confidence);
        
        if (status != SGX_SUCCESS) {
            std::ostringstream es; es << "Failed to execute computation in enclave (sgx=0x" << std::hex << (int)status << std::dec << ")";
            throw std::runtime_error(es.str());
        }
        
        // 创建计算结果
        ComputationResult result;
        result.result_id = "result_" + document_id + "_" + std::to_string(std::time(nullptr));
        result.computation_type = computationTypeToString(computation_type);
        result.result_data = std::string(result_buffer);
        result.accuracy = accuracy;
        result.confidence = confidence;
        result.timestamp = std::to_string(std::time(nullptr));
        
        // 更新统计信息
        auto end_time = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time);
        
        updateStatistics("total_computations", std::to_string(std::stoi(m_statistics["total_computations"]) + 1));
        updateStatistics("successful_computations", std::to_string(std::stoi(m_statistics["successful_computations"]) + 1));
        
        // 更新平均计算时间
        int total_computations = std::stoi(m_statistics["total_computations"]);
        double current_avg = std::stod(m_statistics["average_computation_time"]);
        double new_avg = (current_avg * (total_computations - 1) + duration.count()) / total_computations;
        updateStatistics("average_computation_time", std::to_string(new_avg));
        
        return result;
        
    } catch (const std::exception& e) {
        std::cerr << "Computation execution failed: " << e.what() << std::endl;
        updateStatistics("failed_computations", std::to_string(std::stoi(m_statistics["failed_computations"]) + 1));
        
        // 返回错误结果
        ComputationResult error_result;
        error_result.result_id = "error_" + document_id + "_" + std::to_string(std::time(nullptr));
        error_result.computation_type = computationTypeToString(computation_type);
        error_result.result_data = "ERROR: " + std::string(e.what());
        error_result.accuracy = 0.0;
        error_result.confidence = 0.0;
        error_result.timestamp = std::to_string(std::time(nullptr));
        
        return error_result;
    }
}

std::vector<ComputationResult> ComputationService::executeBatchComputation(
    const std::vector<std::string>& document_ids,
    const std::vector<std::string>& document_contents,
    ComputationType computation_type,
    const std::map<std::string, std::string>& parameters) {
    
    std::vector<ComputationResult> results;
    
    if (document_ids.size() != document_contents.size()) {
        std::cerr << "Document IDs and contents size mismatch" << std::endl;
        return results;
    }
    
    for (size_t i = 0; i < document_ids.size(); ++i) {
        ComputationResult result = executeComputation(document_ids[i], document_contents[i], computation_type, parameters);
        results.push_back(result);
    }
    
    return results;
}

std::vector<std::string> ComputationService::getSupportedComputationTypes() {
    return {
        "sum",
        "difference",
        "mean",
        "variance",
        "sort",
        "maximum",
        "minimum",
        "search",
        "linear_regression",
        "logistic_regression",
        "welch_ttest"
    };
}

std::string ComputationService::computationTypeToString(ComputationType type) {
    switch (type) {
        case ComputationType::SUM: return "sum";
        case ComputationType::DIFFERENCE: return "difference";
        case ComputationType::MEAN: return "mean";
        case ComputationType::VARIANCE: return "variance";
        case ComputationType::SORT: return "sort";
        case ComputationType::MAXIMUM: return "maximum";
        case ComputationType::MINIMUM: return "minimum";
        case ComputationType::SEARCH: return "search";
        case ComputationType::LINEAR_REGRESSION: return "linear_regression";
        case ComputationType::LOGISTIC_REGRESSION: return "logistic_regression";
        case ComputationType::WELCH_TTEST: return "welch_ttest";
        default: return "unknown";
    }
}

std::map<std::string, std::string> ComputationService::getComputationParameters(ComputationType computation_type) {
    std::map<std::string, std::string> parameters;
    
    switch (computation_type) {
        case ComputationType::SUM:
        case ComputationType::DIFFERENCE:
        case ComputationType::MEAN:
        case ComputationType::VARIANCE:
        case ComputationType::MAXIMUM:
        case ComputationType::MINIMUM:
            // 这些基础统计算法不需要参数
            break;
            
        case ComputationType::SORT:
            parameters["order"] = "ascending";  // 或 "descending"
            break;
            
        case ComputationType::SEARCH:
            parameters["target"] = "0.0";  // 要搜索的目标值
            parameters["method"] = "linear";  // 或 "binary"
            break;
            
        case ComputationType::LINEAR_REGRESSION:
            parameters["learning_rate"] = "0.01";
            parameters["max_iterations"] = "1000";
            parameters["regularization"] = "0.1";
            break;
            
        case ComputationType::LOGISTIC_REGRESSION:
            parameters["learning_rate"] = "0.01";
            parameters["max_iterations"] = "1000";
            parameters["regularization"] = "0.1";
            break;
    }
    
    return parameters;
}

bool ComputationService::isRunning() const {
    return m_running;
}

std::map<std::string, std::string> ComputationService::getStatistics() const {
    std::lock_guard<std::mutex> lock(m_stats_mutex);
    return m_statistics;
}

// =========================
// CSV 数据集：加载与预处理
// =========================
static std::string serializeRowsToText(const std::vector<std::vector<double>>& rows){
    std::string out;
    out.reserve(rows.size() * 64);
    for (size_t i=0;i<rows.size();++i){
        const auto& r = rows[i];
        for (size_t j=0;j<r.size();++j){
            if (j) out.push_back(',');
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%.10f", r[j]);
            out.append(buf);
        }
        out.push_back('\n');
    }
    return out;
}

// 从原始 CSV 中抽取指定列（去掉表头），返回每行的原始字符串值
static bool extractColumnValues(const std::string& file_path, const std::string& col_name, std::vector<std::string>& out_vals){
    std::ifstream file(file_path);
    if (!file.is_open()) return false;
    std::string line;
    if (!std::getline(file, line)) return false;
    // 解析表头
    std::vector<std::string> headers;
    {
        std::istringstream iss(line);
        std::string token;
        while (std::getline(iss, token, ',')) headers.push_back(token);
    }
    int idx = -1;
    for (size_t i=0;i<headers.size();++i){ if (headers[i] == col_name){ idx = (int)i; break; } }
    if (idx < 0) return false;
    // 逐行读取该列
    while (std::getline(file, line)){
        if (line.empty()) { out_vals.push_back(""); continue; }
        std::vector<std::string> cols;
        std::istringstream iss(line);
        std::string t;
        while (std::getline(iss, t, ',')) cols.push_back(t);
        if (idx < (int)cols.size()) out_vals.push_back(cols[(size_t)idx]); else out_vals.push_back("");
    }
    return true;
}

// 规范化算法名：去首尾空白并转小写
static std::string normalizeAlgoName(const std::string& s){
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
    while (b > a && (s[b-1] == ' ' || s[b-1] == '\t' || s[b-1] == '\r' || s[b-1] == '\n')) b--;
    std::string t = s.substr(a, b - a);
    for (char& c : t){ if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a'); }
    return t;
}

// 按 gender 拆分两组（Male/Female），提取某个数值列（默认 num_medications）
static bool extractGenderGroupsNumeric(const std::string& file_path, const std::string& value_col,
                                       std::vector<double>& male_vals, std::vector<double>& female_vals){
    std::ifstream file(file_path);
    if (!file.is_open()) return false;
    std::string line;
    if (!std::getline(file, line)) return false;
    // 解析表头
    std::vector<std::string> headers;
    {
        std::istringstream iss(line);
        std::string token;
        while (std::getline(iss, token, ',')) headers.push_back(token);
    }
    int idx_gender = -1, idx_value = -1;
    for (size_t i=0;i<headers.size();++i){
        if (headers[i] == "gender") idx_gender = (int)i;
        if (headers[i] == value_col) idx_value = (int)i;
    }
    if (idx_gender < 0 || idx_value < 0) return false;
    // 逐行解析
    while (std::getline(file, line)){
        if (line.empty()) continue;
        std::vector<std::string> cols;
        std::istringstream iss(line);
        std::string t;
        while (std::getline(iss, t, ',')) cols.push_back(t);
        if (idx_gender >= (int)cols.size() || idx_value >= (int)cols.size()) continue;
        const std::string& g = cols[(size_t)idx_gender];
        const std::string& vs = cols[(size_t)idx_value];
        double v = 0.0;
        try { v = std::stod(vs); } catch(...) { continue; }
        if (g == "Male") male_vals.push_back(v);
        else if (g == "Female") female_vals.push_back(v);
    }
    return (!male_vals.empty() && !female_vals.empty());
}

bool ComputationService::loadCsvDatasetDefault(const std::string& dataset_id, const std::string& file_path){
    try{
        auto res = CSVLoader::preprocessDiabeticDefault(file_path);
        m_numeric_datasets[dataset_id] = serializeRowsToText(res.rows);
        m_dataset_source_csv[dataset_id] = file_path;
        std::cout << "[COM] Loaded dataset '" << dataset_id << "' rows=" << res.rows.size() << " cols=" << (res.rows.empty()?0:res.rows[0].size()) << std::endl;
        return true;
    }catch(const std::exception& e){
        std::cerr << "[COM] loadCsvDatasetDefault failed: " << e.what() << std::endl;
        return false;
    }
}

bool ComputationService::loadCsvDatasetWithOptions(const std::string& dataset_id, const std::string& file_path, const CSVLoader::PreprocessOptions& opts){
    try{
        auto res = CSVLoader::preprocessCSV(file_path, opts);
        m_numeric_datasets[dataset_id] = serializeRowsToText(res.rows);
        m_dataset_source_csv[dataset_id] = file_path;
        std::cout << "[COM] Loaded dataset '" << dataset_id << "' rows=" << res.rows.size() << " cols=" << (res.rows.empty()?0:res.rows[0].size()) << std::endl;
        return true;
    }catch(const std::exception& e){
        std::cerr << "[COM] loadCsvDatasetWithOptions failed: " << e.what() << std::endl;
        return false;
    }
}

bool ComputationService::getDatasetNumericText(const std::string& dataset_id, std::string& out_text) const{
    auto it = m_numeric_datasets.find(dataset_id);
    if (it == m_numeric_datasets.end()) return false;
    out_text = it->second;
    return true;
}

ComputationResult ComputationService::executeOnDataset(const std::string& dataset_id, ComputationType computation_type, const std::map<std::string,std::string>& parameters){
    std::string text;
    if (!getDatasetNumericText(dataset_id, text)){
        ComputationResult err; err.result_id="error_nodataset"; err.computation_type=computationTypeToString(computation_type); err.result_data="ERROR: dataset not loaded"; return err;
    }
    return executeComputation(dataset_id, text, computation_type, parameters);
}

bool ComputationService::createEnclave() {
    sgx_launch_token_t token = {0};
    int updated = 0;

    sgx_status_t status = sgx_create_enclave("enclave.signed.so", SGX_DEBUG_FLAG,
                                            &token, &updated, &m_enclave_id, nullptr);

    if (status != SGX_SUCCESS) {
        std::cerr << "[COM] sgx_create_enclave failed: 0x" << std::hex << (int)status << std::dec << std::endl;
        // fallback: try Enclave/ subdir
        status = sgx_create_enclave("Enclave/enclave.signed.so", SGX_DEBUG_FLAG,
                                    &token, &updated, &m_enclave_id, nullptr);
        if (status != SGX_SUCCESS) {
            std::cerr << "[COM] sgx_create_enclave failed (fallback): 0x" << std::hex << (int)status << std::dec << std::endl;
            return false;
        }
    }

    m_enclave_created = true;
    std::cout << "Enclave created successfully with ID: " << m_enclave_id << std::endl;

    // 初始化 Enclave 内部的计算引擎（必须，否则 execute_computation 直接返回空结果）
    sgx_status_t ist = initialize_computation_engine(m_enclave_id);
    if (ist != SGX_SUCCESS) {
        std::cerr << "[COM] initialize_computation_engine failed: 0x" << std::hex << (int)ist << std::dec << std::endl;
        return false;
    }
    return true;
}

void ComputationService::destroyEnclave() {
    if (m_enclave_created) {
        sgx_destroy_enclave(m_enclave_id);
        m_enclave_created = false;
        std::cout << "Enclave destroyed" << std::endl;
    }
}

bool ComputationService::loadConfiguration() {
    std::ifstream config_file(m_config_path);
    if (!config_file.is_open()) {
        std::cout << "Configuration file not found, using defaults" << std::endl;
        return true;
    }
    
    std::string line;
    while (std::getline(config_file, line)) {
        if (line.empty() || line[0] == '#') continue;
        
        size_t pos = line.find('=');
        if (pos != std::string::npos) {
            std::string key = line.substr(0, pos);
            std::string value = line.substr(pos + 1);
            
            // 去除空格
            key.erase(0, key.find_first_not_of(" \t"));
            key.erase(key.find_last_not_of(" \t") + 1);
            value.erase(0, value.find_first_not_of(" \t"));
            value.erase(value.find_last_not_of(" \t") + 1);
            
            if (key == "port") {
                m_port = std::stoi(value);
            } else if (key == "host") {
                m_host = value;
            } else if (key == "max_connections") {
                m_max_connections = std::stoi(value);
            }
        }
    }
    
    config_file.close();
    return true;
}

void ComputationService::updateStatistics(const std::string& key, const std::string& value) {
    std::lock_guard<std::mutex> lock(m_stats_mutex);
    m_statistics[key] = value;
}

void ComputationService::serviceLoop() {
    std::cout << "Service loop started" << std::endl;
    
    while (m_running) {
        // 这里可以实现网络服务逻辑
        // 目前只是保持服务运行
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    
    std::cout << "Service loop ended" << std::endl;
}

static std::map<std::string,std::string> parseFormUrlEncoded(const std::string& body){
    std::map<std::string,std::string> m;
    auto urlDecode = [](const std::string& s)->std::string{
        std::string o; o.reserve(s.size());
        for (size_t i=0;i<s.size();++i){
            if (s[i] == '+') { o.push_back(' '); }
            else if (s[i] == '%' && i+2<s.size()){
                auto hex = s.substr(i+1,2);
                char ch = (char)strtol(hex.c_str(), nullptr, 16);
                o.push_back(ch); i+=2;
            } else { o.push_back(s[i]); }
        }
        return o;
    };
    size_t start=0;
    while (start < body.size()){
        size_t amp = body.find('&', start);
        std::string pair = body.substr(start, (amp==std::string::npos?body.size():amp)-start);
        size_t eq = pair.find('=');
        if (eq != std::string::npos){
            std::string k = urlDecode(pair.substr(0,eq));
            std::string v = urlDecode(pair.substr(eq+1));
            m[k]=v;
        }
        if (amp==std::string::npos) break; else start = amp+1;
    }
    return m;
}

bool ComputationService::startHttp(int port, const std::string& host){
    m_http.setHandler([this](const std::string& method, const std::string& path, const std::map<std::string,std::string>& headers, const std::string& body){
        return this->httpHandle(method, path, headers, body);
    });
    return m_http.start(port, host);
}

std::string ComputationService::httpHandle(const std::string& method, const std::string& path, const std::map<std::string,std::string>& headers, const std::string& body){
    auto jsonKV = [](const std::string& k, const std::string& v){ std::ostringstream o; o<<"\""<<k<<"\":\""; for(char c: v){ if (c=='"') o<<"\\\""; else o<<c; } o<<"\""; return o.str(); };
    auto jsonNum = [](const std::string& k, double v){ std::ostringstream o; o<<"\""<<k<<"\":"<<v; return o.str(); };

    auto methodUp = method; for (auto& c: methodUp) c = (char)toupper(c);
    if (methodUp == "POST" && (path == "/loadcsv" || path == "/api/com/loadcsv")){
        std::map<std::string,std::string> p = parseFormUrlEncoded(body);
        std::string ds = p.count("dataset_id")?p["dataset_id"]:"diabetic";
        std::string mode = p.count("mode")?p["mode"]:"diabetic";
        std::string content = p.count("content")?p["content"]:"";
        std::string content_b64 = p.count("content_base64")?p["content_base64"]:"";
        std::string file_path = p.count("path")?p["path"]:"";
        bool ok=false;
        std::string usedPath;
        try{
            if (!content_b64.empty() || !content.empty()){
                // 将内容落地保存为 data/<dataset_id>.csv
                std::string dir = "data";
                ::mkdir(dir.c_str(), 0755);
                usedPath = dir + "/" + ds + ".csv";
                std::string bin;
                if (!content_b64.empty()){
                    // 简单 base64 解码（浏览器标准 b64 无换行）
                    static const std::string b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
                    std::string in = content_b64; while(!in.empty() && in.back()=='=') in.pop_back();
                    int val=0, valb=-8; for (unsigned char c : in){ int d = b64.find(c); if (d==std::string::npos) continue; val=(val<<6)+d; valb+=6; if (valb>=0){ unsigned char out=(unsigned char)((val>>valb)&0xFF); bin.push_back((char)out); valb-=8; } }
                } else {
                    bin = content;
                }
                std::ofstream of(usedPath, std::ios::binary); of.write(bin.data(), (std::streamsize)bin.size());
                of.close();
            } else if (!file_path.empty()){
                usedPath = file_path;
            } else {
                // 未提供内容或路径：使用默认 COM 内部 CSV（多路径回退）
                auto try_paths2 = std::vector<std::string>{
                    "diabetic.csv",
                    "data/diabetic.csv",
                    "./COM/diabetic.csv",
                    "diabetic_data.csv",
                    "data/diabetic_data.csv",
                    "./COM/diabetic_data.csv",
                    "/opt/EDMR_f/COM/data/diabetic_data.csv"
                };
                bool found=false;
                for (const auto& p2 : try_paths2) {
                    std::ifstream f2(p2);
                    if (f2.good()) { usedPath = p2; found=true; break; }
                }
                if (!found) return "{\"success\":false,\"message\":\"default CSV not found\"}";
            }
            if (mode == "custom"){
                CSVLoader::PreprocessOptions opts;
                ok = loadCsvDatasetWithOptions(ds, usedPath, opts);
            } else {
                ok = loadCsvDatasetDefault(ds, usedPath);
            }
        }catch(const std::exception& e){
            return std::string("{")+jsonKV("success","false")+","+jsonKV("message", e.what())+"}";
        }
        return std::string("{")+jsonKV("success", ok?"true":"false")+","+jsonKV("dataset_id", ds)+"}";
    }
    if (methodUp == "POST" && (path == "/run" || path == "/api/com/run")){
        std::map<std::string,std::string> p = parseFormUrlEncoded(body);
        std::string ds = p.count("dataset_id")?p["dataset_id"]:"diabetic";
        std::string algos = p["algos"]; // 逗号分隔
        // 可选：限制进入 Enclave 的最大行数，避免一次性传入超大数据导致 SGX 内存不足
        size_t rows_limit = 0;
        if (p.count("rows_limit")) { try { rows_limit = (size_t)std::stoul(p["rows_limit"]); } catch(...) { rows_limit = 0; } }
        if (algos.empty()) return "{\"success\":false,\"message\":\"missing algos\"}";
        std::vector<std::string> names;
        { std::stringstream ss(algos); std::string x; while(std::getline(ss,x,',')){ if(!x.empty()) names.push_back(x); } }
        auto t0 = std::chrono::high_resolution_clock::now();
        std::ostringstream res;
        res << "{\"success\":true,\"dataset_id\":\"" << ds << "\",\"results\":[";
        bool first=true;
        for (const auto& nm : names){
            ComputationType t = stringToComputationType(nm);
            // 读取数据文本；若设置 rows_limit，则截断前 N 行传入 Enclave
            std::string text;
            ComputationResult r;
            double algo_ms = 0.0;
            if (getDatasetNumericText(ds, text)) {
                std::string payload;
                if (rows_limit > 0) {
                    size_t count = 0, pos = 0;
                    while (pos < text.size() && count < rows_limit) {
                        size_t nl = text.find('\n', pos);
                        if (nl == std::string::npos) { pos = text.size(); break; }
                        pos = nl + 1; ++count;
                    }
                    payload = text.substr(0, pos);
                } else {
                    payload = text;
                }

                // 统一准备算法参数（含 search 的默认 target/method 等）
                std::map<std::string,std::string> params = getComputationParameters(t);

                // Welch t-test：构造两组（Male/Female）的 num_medications 输入（两行）
                if (t == ComputationType::WELCH_TTEST) {
                    std::string src = "";
                    auto itCsv = m_dataset_source_csv.find(ds);
                    if (itCsv != m_dataset_source_csv.end()) src = itCsv->second;
                    if (src.empty()) {
                        std::vector<std::string> cands = {
                            // 优先指定的绝对路径（用于 Welch）
                            "/opt/EDMR_f/COM/data/diabetic_data.csv",
                            // 回退
                            "diabetic_data.csv","data/diabetic_data.csv","./COM/diabetic_data.csv",
                            "diabetic.csv","data/diabetic.csv","./COM/diabetic.csv",
                            "/opt/EDMR_f/COM/data/diabetic_data.csv"
                        };
                        for (const auto& pth : cands){ std::ifstream f(pth); if (f.good()){ src = pth; break; } }
                    }
                    std::vector<double> male, female;
                    if (!src.empty() && extractGenderGroupsNumeric(src, "num_medications", male, female)) {
                        std::ostringstream oss;
                        for (size_t i=0;i<male.size();++i){ if (i) oss<<','; oss<<std::fixed<<std::setprecision(10)<<male[i]; }
                        oss<<'\n';
                        for (size_t i=0;i<female.size();++i){ if (i) oss<<','; oss<<std::fixed<<std::setprecision(10)<<female[i]; }
                        payload = oss.str();
                    } else {
                        r.result_id="error_welch_input"; r.computation_type=nm; r.result_data="ERROR: failed to build male/female groups from CSV"; algo_ms=0.0;
                        if (!first) res << ","; first=false;
                        res << "{\"algo\":\"" << nm << "\",\"result\":\"" ;
                        std::string rd = r.result_data; for(char c: rd){ if (c=='\"') res<<"\\\""; else if (c=='\n') res<<"\\n"; else res<<c; }
                        res << "\",\"time_ms\":" << algo_ms << "}";
                        continue;
                    }
                }

                // 若为回归算法且只有单列数据，则优先尝试从源 CSV 导入真实标签列（服务端合成两列：x,y）
                // - logistic_regression：默认 label_col=readmitted（可通过请求参数覆盖）并二值化（NO->0，其他->1）
                // - linear_regression：默认 label_col=time_in_hospital（可覆盖），按数值解析
                if ((t == ComputationType::LINEAR_REGRESSION || t == ComputationType::LOGISTIC_REGRESSION)) {
                    // 统计首行列数
                    size_t firstNl = payload.find('\n');
                    std::string firstLine = (firstNl == std::string::npos) ? payload : payload.substr(0, firstNl);
                    size_t colCount = 0;
                    if (!firstLine.empty()) {
                        colCount = 1;
                        for (char c : firstLine) if (c == ',') colCount++;
                    }
                    if (colCount <= 1) {
                        // 需要生成第二列：先尝试从源 CSV 读取真实标签；失败时保持兼容的退化构造
                        std::string labelCol;
                        auto itCsv = m_dataset_source_csv.find(ds);
                        bool built = false;
                        if (t == ComputationType::LOGISTIC_REGRESSION) labelCol = (p.count("label_col")? p.at("label_col") : "readmitted");
                        else labelCol = (p.count("label_col")? p.at("label_col") : "time_in_hospital");
                        if (itCsv != m_dataset_source_csv.end() && !labelCol.empty()) {
                            std::vector<std::string> labels;
                            if (extractColumnValues(itCsv->second, labelCol, labels) && !labels.empty()) {
                                std::string out; out.reserve(payload.size() * 2);
                                size_t pos = 0; size_t ri = 0;
                                while (pos < payload.size()) {
                                    size_t nl = payload.find('\n', pos);
                                    std::string line = (nl == std::string::npos) ? payload.substr(pos) : payload.substr(pos, nl - pos);
                                    if (!line.empty()) {
                                        out.append(line);
                                        out.push_back(',');
                                        std::string lab = (ri < labels.size()) ? labels[ri] : "";
                                        if (t == ComputationType::LOGISTIC_REGRESSION) {
                                            // 允许数值/文本：NO->0，其它->1
                                            bool used = false;
                                            try {
                                                size_t idx=0; double v = std::stod(lab, &idx);
                                                if (idx == lab.size()) { out.append(v >= 0.5 ? "1" : "0"); used = true; }
                                            } catch (...) {}
                                            if (!used) {
                                                std::string L = lab; for(char& c: L){ if (c>='A'&&c<='Z') c = (char)(c-'A'+'a'); }
                                                if (L == "no") out.append("0"); else out.append("1");
                                            }
                                        } else {
                                            // 线性回归：数值解析失败则置 0
                                            try { (void)std::stod(lab); out.append(lab); } catch (...) { out.append("0"); }
                                        }
                                        ri++;
                                    }
                                    out.push_back('\n');
                                    if (nl == std::string::npos) break; else pos = nl + 1;
                                }
                                payload.swap(out);
                                built = true;
                            }
                        }
                        if (!built) {
                            // 回退策略：与之前相同的合成方式
                            if (t == ComputationType::LINEAR_REGRESSION) {
                                // y = x
                                std::string out; out.reserve(payload.size() * 2);
                                size_t pos = 0;
                                while (pos < payload.size()) {
                                    size_t nl = payload.find('\n', pos);
                                    std::string line = (nl == std::string::npos) ? payload.substr(pos) : payload.substr(pos, nl - pos);
                                    if (!line.empty()) {
                                        out.append(line);
                                        out.push_back(',');
                                        out.append(line);
                                    }
                                    out.push_back('\n');
                                    if (nl == std::string::npos) break; else pos = nl + 1;
                                }
                                payload.swap(out);
                            } else {
                                // 逻辑回归：均值阈值二值化
                                double sum = 0.0; size_t cnt = 0;
                                { size_t pos = 0; while (pos < payload.size()) { size_t nl = payload.find('\n', pos); std::string line = (nl == std::string::npos) ? payload.substr(pos) : payload.substr(pos, nl - pos); if (!line.empty()) { try { sum += std::stod(line); cnt++; } catch (...) {} } if (nl == std::string::npos) break; else pos = nl + 1; } }
                                double mean = (cnt ? (sum / (double)cnt) : 0.0);
                                std::string out; out.reserve(payload.size() * 2);
                                { size_t pos = 0; while (pos < payload.size()) { size_t nl = payload.find('\n', pos); std::string line = (nl == std::string::npos) ? payload.substr(pos) : payload.substr(pos, nl - pos); if (!line.empty()) { double x = 0.0; try { x = std::stod(line); } catch (...) { x = 0.0; } int y = (x >= mean) ? 1 : 0; out.append(line); out.push_back(','); out.append(y ? "1" : "0"); } out.push_back('\n'); if (nl == std::string::npos) break; else pos = nl + 1; } }
                                payload.swap(out);
                            }
                        }
                    }
                }

                // 仅对 ECALL 执行计时（不计入取数/截断等准备开销）
                auto a0 = std::chrono::high_resolution_clock::now();
                r = executeComputation(ds, payload, t, params);
                auto a1 = std::chrono::high_resolution_clock::now();
                algo_ms = std::chrono::duration<double, std::milli>(a1 - a0).count();

                // 如 Enclave 返回中包含 [[E_TIME_MS:...]] 前缀，优先采用该时间并去除标记
                if (!r.result_data.empty()) {
                    const std::string tag = "[[E_TIME_MS:";
                    size_t p = r.result_data.find(tag);
                    if (p != std::string::npos) {
                        size_t q = r.result_data.find("]]", p + tag.size());
                        if (q != std::string::npos) {
                            std::string val = r.result_data.substr(p + tag.size(), q - (p + tag.size()));
                            try {
                                double v = std::stod(val);
                                if (v > 0.0) { algo_ms = v; } // 仅当 Enclave 计时有效时覆盖
                            } catch(...) {}
                            // 去掉标记及紧随的换行
                            std::string cleaned = r.result_data.substr(0, p);
                            size_t after = q + 2;
                            if (after < r.result_data.size() && r.result_data[after] == '\n') after++;
                            cleaned += r.result_data.substr(after);
                            r.result_data.swap(cleaned);
                        }
                    }
                }
            } else {
                r.result_id="error_nodataset"; r.computation_type=nm; r.result_data="ERROR: dataset not loaded";
            }
            if (!first) res << ","; first=false;
            res << "{\"algo\":\"" << nm << "\",\"result\":";
            // result_data 已是 JSON 或文本，这里统一转义为字符串（若有 E_TIME_MS 标记已被清除）
            std::string rd = r.result_data;
            res << "\"" ;
            for(char c: rd){ if (c=='"') res<<"\\\""; else if (c=='\n') res<<"\\n"; else res<<c; }
            res << "\",\"time_ms\":" << algo_ms << "}";
        }
        auto t1 = std::chrono::high_resolution_clock::now();
        double total_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        res << "],\"compute_total_ms\":" << total_ms << "}";
        return res.str();
    }
    if (methodUp == "GET" && (path == "/algos" || path == "/api/com/algos")){
        // 暴露支持的算法列表
        std::vector<std::string> algos = {
            "sum","difference","mean","variance","sort","maximum","minimum","search","linear_regression","logistic_regression","welch_ttest"
        };
        std::ostringstream o; o<<"{\"algos\":[";
        for (size_t i=0;i<algos.size();++i){ if(i)o<<","; o<<"\""<<algos[i]<<"\""; }
        o<<"]}";
        return o.str();
    }
    return "{\"error\":\"not found\"}";
}

bool ComputationService::processClientRequest(const std::string& request, std::string& response) {
    // 解析请求
    std::istringstream iss(request);
    std::string command;
    iss >> command;
    
    if (command == "compute") {
        // 解析文档ID、内容和计算类型
        std::string doc_id, content, type_str;
        iss >> doc_id >> content >> type_str;
        
        // 执行计算
        ComputationType type = stringToComputationType(type_str);
        ComputationResult result = executeComputation(doc_id, content, type);
        
        response = "result: " + result.result_id + " " + result.result_data;
        return true;
        
    } else if (command == "status") {
        response = "status: running";
        return true;
    } else if (command == "stats") {
        auto stats = getStatistics();
        response = "stats:";
        for (const auto& stat : stats) {
            response += " " + stat.first + "=" + stat.second;
        }
        return true;
    } else if (command == "loadcsv") {
        // loadcsv <dataset_id> <file_path> [diabetic|custom]
        std::string ds, path, mode;
        iss >> ds >> path >> mode;
        bool ok=false;
        if (mode == "custom"){
            CSVLoader::PreprocessOptions opts;
            // 简化：custom 走默认全列选择 + 标准化；如需定制可扩展命令格式
            ok = loadCsvDatasetWithOptions(ds, path, opts);
        } else {
            ok = loadCsvDatasetDefault(ds, path);
        }
        response = ok ? ("ok: dataset " + ds + " loaded") : "error: loadcsv failed";
        return ok;
    } else if (command == "run") {
        // run <dataset_id> <type>
        std::string ds, type_str;
        iss >> ds >> type_str;
        ComputationType type = stringToComputationType(type_str);
        auto r = executeOnDataset(ds, type);
        response = r.result_data;
        return true;
    }
    
    response = "error: unknown command";
    return false;
}

// duplicate removed

ComputationType ComputationService::stringToComputationType(const std::string& type_str) {
    std::string s = normalizeAlgoName(type_str);
    if (s == "sum") return ComputationType::SUM;
    if (s == "difference") return ComputationType::DIFFERENCE;
    if (s == "mean") return ComputationType::MEAN;
    if (s == "variance") return ComputationType::VARIANCE;
    if (s == "sort") return ComputationType::SORT;
    if (s == "maximum") return ComputationType::MAXIMUM;
    if (s == "minimum") return ComputationType::MINIMUM;
    if (s == "search") return ComputationType::SEARCH;
    if (s == "linear_regression") return ComputationType::LINEAR_REGRESSION;
    if (s == "logistic_regression") return ComputationType::LOGISTIC_REGRESSION;
    if (s == "welch_ttest") return ComputationType::WELCH_TTEST;
    // 未知值：返回一个安全默认（sum），避免误触发线性回归
    return ComputationType::SUM;
}

int main(int argc, char* argv[]) {
    std::cout << "COM Computation Component Starting..." << std::endl;
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
    ComputationService service;
    g_computation_service = &service;
    if (!service.initialize()) {
        std::cerr << "Failed to initialize computation service" << std::endl;
        return 1;
    }
    if (!service.start()) {
        std::cerr << "Failed to start computation service" << std::endl;
        return 1;
    }
    std::cout << "COM Computation Service is running. Press Ctrl+C to stop." << std::endl;
    while (service.isRunning()) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    std::cout << "COM Computation Service stopped." << std::endl;
    return 0;
}

