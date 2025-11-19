#include "StorageApi.h"
#include <iostream>
#include <sstream>
#include <fstream>
#include <filesystem>
#include <chrono>
#include <cstring>
#include <cctype>
#include <vector>
#include <array>
#include <iomanip>
#include <cstdio>
#if defined(__linux__) || defined(__APPLE__)
#  include <openssl/evp.h>
#  include <openssl/rand.h>
#  include <openssl/sha.h>
#  define HAVE_OPENSSL 1
#else
#  define HAVE_OPENSSL 0
#endif


namespace {
std::string escapeJson(const std::string& input) {
    std::string output;
    output.reserve(input.size() + 8);
    for (unsigned char ch : input) {
        switch (ch) {
            case '"': output += "\\\""; break;
            case '\\': output += "\\\\"; break;
            case '\b': output += "\\b"; break;
            case '\f': output += "\\f"; break;
            case '\n': output += "\\n"; break;
            case '\r': output += "\\r"; break;
            case '\t': output += "\\t"; break;
            default:
                if (ch < 0x20) {
                    char buf[7];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(ch));
                    output.append(buf);
                } else {
                    output.push_back(static_cast<char>(ch));
                }
                break;
        }
    }
    return output;
}
}

StorageApi::StorageApi() {
    m_http_server = std::make_unique<HttpServer>();
    m_storage_service = std::make_unique<StorageService>();
}

StorageApi::~StorageApi() {
    stop();
}

bool StorageApi::initialize(int port) {
    (void)port;
    loadConfig();
    
    if (!m_storage_service->initialize(m_storage_path, m_port, 100)) {
        std::cerr << "Failed to initialize storage service" << std::endl;
        return false;
    }
    std::cerr << "[STO] Manual-upload-only mode: no default dataset will be auto-built" << std::endl;
    
    m_http_server->registerRoute("GET", "/health", 
        [this](const std::map<std::string, std::string>& params) {
            return handleHealth(params);
        });
    
    m_http_server->registerRoute("POST", "/store", 
        [this](const std::map<std::string, std::string>& params) {
            return handleStoreDocument(params);
        });
    
    m_http_server->registerRoute("GET", "/retrieve", 
        [this](const std::map<std::string, std::string>& params) {
            return handleRetrieveDocument(params);
        });
    
    m_http_server->registerRoute("POST", "/build-index", 
        [this](const std::map<std::string, std::string>& params) {
            return handleBuildIndex(params);
        });
    
    m_http_server->registerRoute("POST", "/search", 
        [this](const std::map<std::string, std::string>& params) {
            return handleSearch(params);
        });
    m_http_server->registerRoute("GET", "/search", 
        [this](const std::map<std::string, std::string>& params) {
            return handleSearch(params);
        });
    m_http_server->registerRoute("POST", "/search-encrypted", 
        [this](const std::map<std::string, std::string>& params) {
            return handleSearchEncrypted(params);
        });
    m_http_server->registerRoute("GET", "/search-encrypted", 
        [this](const std::map<std::string, std::string>& params) {
            return handleSearchEncrypted(params);
        });
    
    m_http_server->registerRoute("GET", "/statistics", 
        [this](const std::map<std::string, std::string>& params) {
            return handleStatistics(params);
        });
    m_http_server->registerRoute("GET", "/dict-idf", 
        [this](const std::map<std::string, std::string>& params) {
            return handleDictIDF(params);
        });
    m_http_server->registerRoute("GET", "/enc-params", 
        [this](const std::map<std::string, std::string>& params) {
            return handleEncParams(params);
        });
    m_http_server->registerRoute("POST", "/build-index-from-store",
        [this](const std::map<std::string, std::string>& params) {
            return handleBuildIndexFromUploads(params);
        });

    m_http_server->registerRoute("POST", "/upload-dict-idf",
        [this](const std::map<std::string, std::string>& params){
            return handleUploadDictIDF(params);
        });

    m_http_server->registerRoute("POST", "/upload-encrypted-doc",
        [this](const std::map<std::string, std::string>& params){
            return handleUploadEncryptedDoc(params);
        });
    m_http_server->registerRoute("POST", "/upload-index-file",
        [this](const std::map<std::string, std::string>& params){
            return handleUploadIndexFile(params);
        });
    m_http_server->registerRoute("POST", "/upload-index-zip", 
        [this](const std::map<std::string, std::string>& params){
            return handleUploadIndexZip(params);
        });
    m_http_server->registerRoute("POST", "/upload-mapping-csv",
        [this](const std::map<std::string, std::string>& params){
            return handleUploadMappingCsv(params);
        });
    m_http_server->registerRoute("POST", "/upload-dataset-zip",
        [this](const std::map<std::string, std::string>& params){
            return handleUploadDatasetZip(params);
        });
    m_http_server->registerRoute("POST", "/set-encrypt-ms",
        [this](const std::map<std::string, std::string>& params){
            return handleSetEncryptMs(params);
        });
    m_http_server->registerRoute("POST", "/map-doc-ids",
        [this](const std::map<std::string, std::string>& params){
            return handleMapDocIds(params);
        });
    m_http_server->registerRoute("GET", "/map-doc-ids",
        [this](const std::map<std::string, std::string>& params){
            return handleMapDocIds(params);
        });
    m_http_server->registerRoute("GET", "/storage-usage",
        [this](const std::map<std::string, std::string>& params){
            return handleStorageUsage(params);
        });
    m_http_server->registerRoute("GET", "/datasets",
        [this](const std::map<std::string, std::string>& params){
            return handleDatasets(params);
        });
    
    return true;
}

static inline std::string dsJoin(const std::string& base, const std::string& dsid) {
    if (dsid.empty()) return base;
    if (!base.empty() && base.back() == '/') return base + dsid;
    return base + "/" + dsid;
}

bool StorageApi::start() {
    return m_http_server->start(m_port, m_host);
}

void StorageApi::stop() {
    m_http_server->stop();
}

bool StorageApi::isRunning() const {
    return m_http_server->isRunning();
}

std::string StorageApi::handleHealth(const std::map<std::string, std::string>& params) {
    (void)params; 
    return createJsonResponse(true, "STO service is healthy", "");
}

std::string StorageApi::handleStoreDocument(const std::map<std::string, std::string>& params) {
    try {
        auto do_it = params.find("do_id");
        if (do_it != params.end() && !do_it->second.empty()) {
            long long us=0; bool ok=false;
            if (callVerVerifyDo(do_it->second, us, ok)) {
                m_last_auth_do_us = us;
                if (!ok) {
                    return createJsonResponse(false, "verify-do failed", "{\"verify_us\":"+std::to_string(us)+"}");
                }
            }
        }
        auto ds_it = params.find("dataset_id");
        if (ds_it != params.end() && !ds_it->second.empty()) {
            m_storage_service->setActiveDataset(ds_it->second);
        }
        auto doc_id_it = params.find("document_id");
        auto content_it = params.find("content");
        
        if (doc_id_it == params.end() || content_it == params.end()) {
            return createJsonResponse(false, "Missing document_id or content parameter", "");
        }
        
        std::string doc_id = doc_id_it->second;
        std::string content = content_it->second;
        
        if (m_storage_service->storeDocument(doc_id, content)) {
            return createJsonResponse(true, "Document stored successfully", "");
        } else {
            return createJsonResponse(false, "Failed to store document", "");
        }
        
    } catch (const std::exception& e) {
        return createJsonResponse(false, "Error: " + std::string(e.what()), "");
    }
}

std::string StorageApi::handleRetrieveDocument(const std::map<std::string, std::string>& params) {
    try {
        auto doc_id_it = params.find("document_id");
        if (doc_id_it == params.end()) {
            return createJsonResponse(false, "Missing document_id parameter", "");
        }
        
        std::string doc_id = doc_id_it->second;
        std::string content = m_storage_service->retrieveDocument(doc_id);
        
        if (!content.empty()) {
            return createJsonResponse(true, "Document retrieved successfully", content);
        } else {
            return createJsonResponse(false, "Document not found", "");
        }
        
    } catch (const std::exception& e) {
        return createJsonResponse(false, "Error: " + std::string(e.what()), "");
    }
}

std::string StorageApi::handleBuildIndex(const std::map<std::string, std::string>& params) {
    try {
        auto ds_it = params.find("dataset_id");
        if (ds_it != params.end() && !ds_it->second.empty()) {
            m_storage_service->setActiveDataset(ds_it->second);
        }
        auto dataset_path_it = params.find("dataset_path");
        if (dataset_path_it == params.end()) {
            return createJsonResponse(false, "Missing dataset_path parameter", "");
        }
        
        std::string dataset_path = dataset_path_it->second;
        auto t0 = std::chrono::steady_clock::now();
        bool ok = m_storage_service->buildIndex(dataset_path);
        auto t1 = std::chrono::steady_clock::now();
        auto build_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();

        std::ostringstream data;
        data << "{\"metrics\":{\"build_ms\":" << build_ms << "}}";

        if (ok) {
            return createJsonResponse(true, "Index built successfully", data.str());
        } else {
            return createJsonResponse(false, "Failed to build index", data.str());
        }
        
    } catch (const std::exception& e) {
        return createJsonResponse(false, "Error: " + std::string(e.what()), "");
    }
}

std::string StorageApi::handleBuildIndexFromUploads(const std::map<std::string, std::string>& params) {
    try {
        auto ds_it = params.find("dataset_id");
        if (ds_it != params.end() && !ds_it->second.empty()) {
            m_storage_service->setActiveDataset(ds_it->second);
        }
        int max_docs = 0;
        auto md_it = params.find("max_docs");
        if (md_it != params.end()) { try { max_docs = std::stoi(md_it->second); } catch (...) {} }

        bool ok = (max_docs > 0)
            ? m_storage_service->buildIndexFromUploads(max_docs)
            : m_storage_service->buildIndexFromUploads();

        if (ok) {
            return createJsonResponse(true, "Index built from uploads", "");
        } else {
            return createJsonResponse(false, "Failed to build index from uploads", "");
        }
    } catch(const std::exception& e) {
        return createJsonResponse(false, std::string("Error: ")+e.what(), "");
    }
}

std::string StorageApi::handleSearch(const std::map<std::string, std::string>& params) {
    try {
        auto ds_it = params.find("dataset_id");
        if (ds_it != params.end() && !ds_it->second.empty()) {
            m_storage_service->setActiveDataset(ds_it->second);
        }
        auto kw_it = params.find("keywords");
        auto qv_it = params.find("query_vector");
        auto topk_it = params.find("top_k");
        int top_k = 10;
        if (topk_it != params.end()) {
            try { top_k = std::stoi(topk_it->second); } catch (...) {}
        }

        if (kw_it != params.end() && !kw_it->second.empty()) {
            std::vector<std::string> keywords = parseKeywords(kw_it->second);
            if (keywords.empty()) {
                return createJsonResponse(false, "No valid keywords in query", "{\"results\":[],\"count\":0}");
            }

            auto results = m_storage_service->searchByKeywords(keywords, top_k);
            std::vector<std::pair<std::string, std::string>> hits;
            for (size_t i = 0; i + 1 < results.size(); i += 2) {
                hits.emplace_back(results[i], results[i + 1]);
            }

            std::ostringstream raw_lines;
            std::ostringstream data;
            data << "{";
            data << "\"query\":\"" << escapeJson(kw_it->second) << "\",";
            data << "\"requested_top_k\":" << top_k << ",";
            data << "\"count\":" << hits.size() << ",";
            data << "\"results\":[";
            for (size_t i = 0; i < hits.size(); ++i) {
                const auto& raw_path = hits[i].first;
                const auto& score_text = hits[i].second;
                std::string normalized_path = normalizeDocPath(raw_path);

                double score_value = 0.0;
                bool has_score = false;
                if (!score_text.empty()) {
                    try {
                        score_value = std::stod(score_text);
                        has_score = true;
                    } catch (...) {
                        has_score = false;
                    }
                }

                if (i > 0) data << ",";
                data << "{";
                data << "\"rank\":" << (i + 1) << ",";
                data << "\"raw_path\":\"" << escapeJson(raw_path) << "\",";
                data << "\"filename\":\"" << escapeJson(normalized_path) << "\",";
                if (has_score) {
                    std::ostringstream num;
                    num << std::fixed << std::setprecision(6) << score_value;
                    data << "\"score\":" << num.str() << ",";
                } else {
                    data << "\"score\":null,";
                }
                data << "\"score_text\":\"" << escapeJson(score_text) << "\"";
                data << "}";

                raw_lines << raw_path << "\n" << score_text << "\n";
            }
            data << "],";
            data << "\"raw_lines\":\"" << escapeJson(raw_lines.str()) << "\"";
            data << "}";

            return createJsonResponse(true, "Search completed", data.str());
        }

        if (qv_it != params.end() && !qv_it->second.empty()) {
            std::vector<std::string> parts = split(qv_it->second, ',');
            std::vector<double> qv; qv.reserve(parts.size());
            for (const auto& p : parts) {
                try { qv.push_back(std::stod(p)); } catch (...) {}
            }
            auto results = m_storage_service->searchIndex(qv, top_k);
            std::ostringstream oss;
            oss << "[";
            for (size_t i = 0; i < results.size(); ++i) {
                if (i > 0) oss << ",";
                oss << "\"" << results[i] << "\"";
            }
            oss << "]";
            return createJsonResponse(true, "Search completed", oss.str());
        }

        return createJsonResponse(false, "Missing keywords or query_vector parameter", "");

    } catch (const std::exception& e) {
        return createJsonResponse(false, "Error: " + std::string(e.what()), "");
    }
}

std::string StorageApi::handleSearchEncrypted(const std::map<std::string, std::string>& params) {
    try {
        auto ds_it = params.find("dataset_id");
        if (ds_it != params.end() && !ds_it->second.empty()) {
            m_storage_service->setActiveDataset(ds_it->second);
        }
        auto td_it = params.find("trapdoor");
        auto topk_it = params.find("top_k");
        if (td_it == params.end() || td_it->second.empty()) {
            return createJsonResponse(false, "Missing trapdoor parameter", "");
        }
        int top_k = 10;
        if (topk_it != params.end()) { try { top_k = std::stoi(topk_it->second); } catch (...) {} }

        std::vector<std::string> parts = split(td_it->second, ',');
        std::vector<double> trapdoor; trapdoor.reserve(parts.size());
        for (const auto& p : parts) { try { trapdoor.push_back(std::stod(p)); } catch (...) {} }
        auto t0 = std::chrono::steady_clock::now();
        auto results = m_storage_service->searchEncrypted(trapdoor, top_k);
        auto t1 = std::chrono::steady_clock::now();
        long long search_us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        std::ostringstream oss;
        oss << "[";
        for (size_t i = 0; i < results.size(); ++i) {
            if (i > 0) oss << ",";
            oss << "\"" << results[i] << "\"";
        }
        oss << "]";
        std::ostringstream resp;
        resp << "{\"success\":true,\"message\":\"Encrypted search completed\",\"data\":"
             << oss.str() << ",\"metrics\":{\"search_us\":" << search_us << "}}";
        return resp.str();
    } catch (const std::exception& e) {
        return createJsonResponse(false, "Error: " + std::string(e.what()), "");
    }
}

std::string StorageApi::handleStatistics(const std::map<std::string, std::string>& params) {
    (void)params;  // 避免未使用参数警告
    try {
        auto ds_it = params.find("dataset_id");
        if (ds_it != params.end() && !ds_it->second.empty()) {
            m_storage_service->setActiveDataset(ds_it->second);
        }
        auto stats = m_storage_service->getStatistics();
        
        std::ostringstream oss;
        oss << "{";
        bool first = true;
        for (const auto& stat : stats) {
            if (!first) oss << ",";
            oss << "\"" << stat.first << "\":\"" << stat.second << "\"";
            first = false;
        }
        oss << ",\"last_encrypt_ms\":\"" << m_last_encrypt_ms << "\"";
        oss << ",\"last_auth_do_us\":\"" << m_last_auth_do_us << "\"";
        oss << "}";
        
        return createJsonResponse(true, "Statistics retrieved", oss.str());
        
    } catch (const std::exception& e) {
        return createJsonResponse(false, "Error: " + std::string(e.what()), "");
    }
}

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <netdb.h>
bool StorageApi::httpGetSimple(const std::string& host, int port, const std::string& path, std::string& resp) {
    resp.clear();
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return false;
    struct sockaddr_in addr{}; addr.sin_family = AF_INET; addr.sin_port = htons(port);
    if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1) {
        struct hostent* he = gethostbyname(host.c_str());
        if (!he) { close(sock); return false; }
        memcpy(&addr.sin_addr, he->h_addr, he->h_length);
    }
    if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) != 0) { close(sock); return false; }
    std::ostringstream req;
    req << "GET " << path << " HTTP/1.1\r\nHost: " << host << "\r\nConnection: close\r\n\r\n";
    std::string s = req.str();
    if (send(sock, s.c_str(), s.size(), 0) < 0) { close(sock); return false; }
    char buf[4096]; int n;
    while ((n = recv(sock, buf, sizeof(buf), 0)) > 0) resp.append(buf, n);
    close(sock);
    size_t p = resp.find("\r\n\r\n");
    if (p != std::string::npos) resp = resp.substr(p+4);
    return true;
}

bool StorageApi::callVerVerifyDo(const std::string& do_id, long long& verify_us, bool& ok) {
    verify_us = 0; ok = false; std::string path = std::string("/verify-do?do_id=") + do_id;
    std::string body;
    if (!httpGetSimple(m_ver_host, m_ver_port, path, body)) return false;
    // "ok":true,"verify_us":12345
    size_t okp = body.find("\"ok\":"); if (okp != std::string::npos) { size_t t = body.find("true", okp); ok = (t != std::string::npos); size_t f = body.find("false", okp); if (f != std::string::npos && (t==std::string::npos || f < t)) ok = false; }
    size_t vp = body.find("\"verify_us\":"); if (vp != std::string::npos) { size_t b = vp + 12; while (b<body.size() && (body[b]==' '||body[b]==':')) ++b; size_t e=b; while (e<body.size() && isdigit(body[e])) ++e; try { verify_us = std::stoll(body.substr(b, e-b)); } catch(...) {} }
    return true;
}

std::string StorageApi::handleDictIDF(const std::map<std::string, std::string>& params) {
    (void)params;
    try {
        auto ds_it = params.find("dataset_id");
        if (ds_it != params.end() && !ds_it->second.empty()) {
            m_storage_service->setActiveDataset(ds_it->second);
        }
        (void)m_storage_service->ensureDictIdfLoadedFromDisk();
        auto dict = m_storage_service->getDictionaryVector();
        auto idf = m_storage_service->getIDFVectorAligned();
        auto arrs = m_storage_service->getArraySVector();
        int dim = m_storage_service->getKeywordDim();
        std::ostringstream oss;
        oss << "{\"dim\":" << dim << ",\"dictionary\":[";
        for (size_t i = 0; i < dict.size(); ++i) {
            if (i) oss << ",";
            oss << "\"" << dict[i] << "\"";
        }
        oss << "],\"idf\":[";
        for (size_t i = 0; i < idf.size(); ++i) {
            if (i) oss << ",";
            oss << idf[i];
        }
        oss << "],\"array_s\":[";
        for (size_t i = 0; i < arrs.size(); ++i) { if (i) oss << ","; oss << arrs[i]; }
        oss << "]}";
        return createJsonResponse(true, "Dict/IDF", oss.str());
    } catch (const std::exception& e) {
        return createJsonResponse(false, "Error: " + std::string(e.what()), "");
    }
}

std::string StorageApi::handleEncParams(const std::map<std::string, std::string>& params) {
    try {
        auto ds_it = params.find("dataset_id");
        if (ds_it != params.end() && !ds_it->second.empty()) {
            m_storage_service->setActiveDataset(ds_it->second);
        }
        (void)m_storage_service->ensureDictIdfLoadedFromDisk();
        auto dict = m_storage_service->getDictionaryVector();
        auto idf = m_storage_service->getIDFVectorAligned();
        auto arrs = m_storage_service->getArraySVector();
        int dim = m_storage_service->getKeywordDim();
        std::ostringstream oss;
        oss << "{\"dim\":" << dim << ",\"dictionary\":[";
        for (size_t i = 0; i < dict.size(); ++i) { if (i) oss << ","; oss << "\"" << dict[i] << "\""; }
        oss << "],\"idf\":[";
        for (size_t i = 0; i < idf.size(); ++i) { if (i) oss << ","; oss << idf[i]; }
        oss << "],\"array_s\":[";
        for (size_t i = 0; i < arrs.size(); ++i) { if (i) oss << ","; oss << arrs[i]; }
        oss << "]}";
        return createJsonResponse(true, "EncParams", oss.str());
    } catch (const std::exception& e) {
        return createJsonResponse(false, "Error: " + std::string(e.what()), "");
    }
}

std::string StorageApi::createJsonResponse(bool success, const std::string& message, const std::string& data) {
    std::ostringstream oss;
    oss << "{";
    oss << "\"success\":" << (success ? "true" : "false") << ",";
    oss << "\"message\":\"" << message << "\"";
    if (!data.empty()) {
        oss << ",\"data\":" << data;
    }
    oss << "}";
    return oss.str();
}

std::string StorageApi::parseJsonRequest(const std::string& json_str) {
    return json_str;
}

std::string StorageApi::handleUploadDictIDF(const std::map<std::string, std::string>& params) {
    try {
        auto ds_it = params.find("dataset_id");
        if (ds_it != params.end() && !ds_it->second.empty()) {
            m_storage_service->setActiveDataset(ds_it->second);
        }
        auto it = params.find("content");
        if (it == params.end() || it->second.empty()) {
            return createJsonResponse(false, "Missing content parameter", "");
        }
        if (!m_storage_service->applyDictIdf(it->second)) {
            return createJsonResponse(false, "applyDictIdf failed", "");
        }
        return createJsonResponse(true, "Dict/IDF uploaded", "");
    } catch (const std::exception& e) {
        return createJsonResponse(false, std::string("Error: ")+e.what(), "");
    }
}

void StorageApi::loadConfig() {
    std::ifstream file("config.ini");
    if (!file.is_open()) return;
    auto ltrim = [](std::string& s){ s.erase(s.begin(), std::find_if(s.begin(), s.end(), [](int ch){ return !std::isspace(ch); })); };
    auto rtrim = [](std::string& s){ s.erase(std::find_if(s.rbegin(), s.rend(), [](int ch){ return !std::isspace(ch); }).base(), s.end()); };
    auto trim = [&](std::string& s){ ltrim(s); rtrim(s); };
    std::string line;
    while (std::getline(file, line)) {
        std::string raw = line; trim(raw);
        if (raw.empty() || raw[0] == '#' || raw[0] == ';' || (raw.front() == '[' && raw.back() == ']')) continue;
        auto pos = raw.find('=');
        if (pos == std::string::npos) continue;
        std::string key = raw.substr(0, pos); trim(key);
        std::string val = raw.substr(pos + 1); trim(val);
        if (key == "port") {
            try { m_port = std::stoi(val); } catch (...) {}
        } else if (key == "host") {
            m_host = val;
        } else if (key == "storage_path" || key == "data_path") {
            m_storage_path = val;
        } else if (key == "dataset_path") {
            m_dataset_path = val;
        } else if (key == "enc_key_path") {
            m_dec_key_path = val;
        } else if (key == "dec_data_dir") {
            m_dec_data_dir = val;
        } else if (key == "dec_mapping_csv") {
            m_dec_mapping_csv = val;
        }
    }
}

std::vector<std::string> StorageApi::split(const std::string& s, char delim) {
    std::vector<std::string> out; std::string cur; std::istringstream iss(s);
    while (std::getline(iss, cur, delim)) {
        if (!cur.empty()) out.push_back(cur);
    }
    return out;
}

std::vector<std::string> StorageApi::parseKeywords(const std::string& raw) const {
    std::vector<std::string> keywords;
    std::string token;
    token.reserve(raw.size());
    auto flush = [&]() {
        if (!token.empty()) {
            keywords.push_back(token);
            token.clear();
        }
    };

    for (char ch : raw) {
        unsigned char c = static_cast<unsigned char>(ch);
        if (std::isspace(c) || ch == ',' || ch == ';' || ch == '|') {
            flush();
        } else {
            token.push_back(ch);
        }
    }
    flush();
    return keywords;
}

std::string StorageApi::normalizeDocPath(const std::string& raw_path) const {
    namespace fs = std::filesystem;
    try {
        if (raw_path.empty()) {
            return raw_path;
        }

        fs::path raw(raw_path);
        std::string normalized = raw.lexically_normal().string();

        if (!m_storage_path.empty()) {
            const std::string tmp_tag1 = "tmp_vec_all";
            const std::string tmp_tag2 = "tmp_vec";
            const std::string tmp_tag3 = "tmp_pick";
            auto pos1 = normalized.find(tmp_tag1);
            auto pos2 = normalized.find(tmp_tag2);
            auto pos3 = normalized.find(tmp_tag3);
            if (pos1 != std::string::npos || pos2 != std::string::npos || pos3 != std::string::npos) {
                fs::path candidate = fs::path(m_storage_path) / raw.filename();
                return candidate.lexically_normal().string();
            }
        }

        return normalized;
    } catch (...) {
        return raw_path;
    }
}

bool decodeBase64(const std::string& input, std::vector<uint8_t>& output) {
    static std::array<int, 256> table;
    static bool table_init = false;
    if (!table_init) {
        table.fill(-1);
        const std::string chars =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
            "abcdefghijklmnopqrstuvwxyz"
            "0123456789+/";
        for (size_t i = 0; i < chars.size(); ++i) {
            table[static_cast<unsigned char>(chars[i])] = static_cast<int>(i);
        }
        table_init = true;
    }

    std::string clean;
    clean.reserve(input.size());
    for (char c : input) {
        if (!std::isspace(static_cast<unsigned char>(c))) {
            clean.push_back(c);
        }
    }

    if (clean.size() % 4 != 0) {
        return false;
    }

    size_t padding = 0;
    if (!clean.empty()) {
        if (clean[clean.size() - 1] == '=') padding++;
        if (clean.size() > 1 && clean[clean.size() - 2] == '=') padding++;
    }

    size_t output_len = (clean.size() / 4) * 3;
    if (padding) output_len -= padding;

    output.clear();
    output.reserve(output_len);

    for (size_t i = 0; i < clean.size(); i += 4) {
        int vals[4];
        for (int j = 0; j < 4; ++j) {
            char c = clean[i + j];
            if (c == '=') {
                vals[j] = 0;
        } else {
                int v = table[static_cast<unsigned char>(c)];
                if (v < 0) {
                    return false;
                }
                vals[j] = v;
            }
        }

        uint8_t byte1 = static_cast<uint8_t>((vals[0] << 2) | ((vals[1] & 0x30) >> 4));
        output.push_back(byte1);

        if (clean[i + 2] != '=') {
            uint8_t byte2 = static_cast<uint8_t>(((vals[1] & 0x0F) << 4) | ((vals[2] & 0x3C) >> 2));
            output.push_back(byte2);
        }

        if (clean[i + 3] != '=') {
            uint8_t byte3 = static_cast<uint8_t>(((vals[2] & 0x03) << 6) | vals[3]);
            output.push_back(byte3);
        }
    }

    return true;
}

std::string StorageApi::handleUploadEncryptedDoc(const std::map<std::string, std::string>& params) {
    try {
        auto t0 = std::chrono::steady_clock::now();
        auto ds_it0 = params.find("dataset_id");
        if (ds_it0 != params.end() && !ds_it0->second.empty()) {
            m_storage_service->setActiveDataset(ds_it0->second);
        }
        auto filename_it = params.find("filename");
        auto content_it = params.find("content");
        auto content_b64_it = params.find("content_base64");
        auto encoding_it = params.find("encoding");
        
        if (filename_it == params.end() || filename_it->second.empty()) {
            return createJsonResponse(false, "Missing filename parameter", "");
        }

        if (content_it == params.end() && content_b64_it == params.end()) {
            return createJsonResponse(false, "Missing content parameter", "");
        }
        
        std::string filename = filename_it->second;
        std::vector<uint8_t> buffer;

        bool expect_base64 = false;
        if (encoding_it != params.end()) {
            expect_base64 = (encoding_it->second == "base64");
        }

        if (content_b64_it != params.end()) {
            std::vector<uint8_t> decoded;
            if (!decodeBase64(content_b64_it->second, decoded)) {
                return createJsonResponse(false, "Failed to decode base64 content", "");
            }
            buffer = std::move(decoded);
        } else if (expect_base64) {
            std::vector<uint8_t> decoded;
            if (!decodeBase64(content_it->second, decoded)) {
                return createJsonResponse(false, "Failed to decode base64 content", "");
            }
            buffer = std::move(decoded);
        } else if (content_it != params.end()) {
            const std::string& content = content_it->second;
            buffer.assign(content.begin(), content.end());
        }

        if (buffer.empty()) {
            return createJsonResponse(false, "File content is empty", "");
        }
        
        std::string dsid0 = m_storage_service->getActiveDataset();
        std::string target_dir = dsJoin(m_storage_path, dsid0) + "/dec_data";
        std::filesystem::create_directories(target_dir);
        
        std::string filepath = target_dir + "/" + filename;
        
        std::ofstream file(filepath, std::ios::binary);
        if (!file.is_open()) {
            return createJsonResponse(false, "Failed to create file: " + filepath, "");
        }
        
        file.write(reinterpret_cast<const char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
        file.close();
        
        if (file.fail()) {
            return createJsonResponse(false, "Failed to write file: " + filepath, "");
            }
        
        std::ostringstream data;
        data << "{\"filepath\":\"" << filepath << "\",\"size\":" << buffer.size() << "}";

        auto t1 = std::chrono::steady_clock::now();
        long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
        long long now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t1.time_since_epoch()).count();
        if (now_ms - m_last_upload_tick_ms > 5000) {
            m_recent_upload_acc_ms = 0;
        }
        m_last_upload_tick_ms = now_ms;
        m_recent_upload_acc_ms += ms;
        m_last_encrypt_ms = m_recent_upload_acc_ms;
        
        return createJsonResponse(true, "Encrypted document uploaded successfully", data.str());
        
    } catch (const std::exception& e) {
        return createJsonResponse(false, "Error: " + std::string(e.what()), "");
    }
}

bool StorageApi::ensureDir(const std::string& path) {
    try { std::filesystem::create_directories(path); return true; } catch (...) { return false; }
}
bool StorageApi::writeFile(const std::string& path, const std::vector<uint8_t>& data) {
    std::ofstream f(path, std::ios::binary);
    if (!f.is_open()) return false;
    f.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    f.close();
    return !f.fail();
}
bool StorageApi::readFile(const std::string& path, std::vector<uint8_t>& data) {
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) return false;
    std::stringstream ss; ss << f.rdbuf(); f.close();
    std::string s = ss.str();
    data.assign(s.begin(), s.end());
    return true;
}
bool StorageApi::sha256(const std::vector<uint8_t>& in, std::vector<uint8_t>& out32) {
    out32.resize(32);
    ::SHA256(in.data(), in.size(), out32.data());
    return true;
#else
    (void)in; (void)out32; return false;
#endif
}
bool StorageApi::aes256CbcEncrypt(const std::vector<uint8_t>& key32,
                                  const std::vector<uint8_t>& plaintext,
                                  std::vector<uint8_t>& out_iv_plus_ct) {
#if HAVE_OPENSSL
    std::vector<uint8_t> iv(16, 0);
    if (RAND_bytes(iv.data(), static_cast<int>(iv.size())) != 1) return false;
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return false;
    int ok = EVP_EncryptInit_ex(ctx, EVP_aes_256_cbc(), nullptr, key32.data(), iv.data());
    if (ok != 1) { EVP_CIPHER_CTX_free(ctx); return false; }
    std::vector<uint8_t> ct(plaintext.size() + 16);
    int outl1 = 0; ok = EVP_EncryptUpdate(ctx, ct.data(), &outl1, plaintext.data(), static_cast<int>(plaintext.size()));
    if (ok != 1) { EVP_CIPHER_CTX_free(ctx); return false; }
    int outl2 = 0; ok = EVP_EncryptFinal_ex(ctx, ct.data() + outl1, &outl2);
    EVP_CIPHER_CTX_free(ctx);
    if (ok != 1) return false;
    ct.resize(outl1 + outl2);
    out_iv_plus_ct.clear();
    out_iv_plus_ct.insert(out_iv_plus_ct.end(), iv.begin(), iv.end());
    out_iv_plus_ct.insert(out_iv_plus_ct.end(), ct.begin(), ct.end());
    return true;
#else
    (void)key32; (void)plaintext; (void)out_iv_plus_ct; return false;
#endif
}
bool StorageApi::extractZip(const std::string& zip_path, const std::string& dst_dir) {
    ensureDir(dst_dir);
    std::ostringstream cmd; cmd << "unzip -oq '" << zip_path << "' -d '" << dst_dir << "'";
    int rc = ::system(cmd.str().c_str());
    return (rc == 0);
}
std::string StorageApi::relativePath(const std::string& root, const std::string& full) {
    std::filesystem::path r = std::filesystem::weakly_canonical(std::filesystem::path(root));
    std::filesystem::path f = std::filesystem::weakly_canonical(std::filesystem::path(full));
    auto rel = std::filesystem::relative(f, r);
    std::string s = rel.string();
    std::replace(s.begin(), s.end(), '\\', '/');
    return s;
}

std::string StorageApi::handleUploadIndexFile(const std::map<std::string, std::string>& params) {
    try {
        auto ds_it = params.find("dataset_id");
        if (ds_it != params.end() && !ds_it->second.empty()) {
            m_storage_service->setActiveDataset(ds_it->second);
        }
        auto filename_it = params.find("filename");
        if (filename_it == params.end() || filename_it->second.empty()) {
            return createJsonResponse(false, "Missing filename parameter", "");
        }
        std::string raw = filename_it->second;
        std::string base = std::filesystem::path(raw).filename().string();
        std::vector<uint8_t> buffer;
        auto c_b64 = params.find("content_base64");
        auto c_txt = params.find("content");
        if (c_b64 != params.end()) {
            if (!decodeBase64(c_b64->second, buffer)) {
                return createJsonResponse(false, "Failed to decode base64 content", "");
            }
        } else if (c_txt != params.end()) {
            const std::string& s = c_txt->second; buffer.assign(s.begin(), s.end());
        } else {
            return createJsonResponse(false, "Missing content parameter", "");
        }
        std::string dsid = m_storage_service->getActiveDataset();
        std::string dst_dir = dsJoin(m_storage_path, dsid) + "/data";
        ensureDir(dst_dir);
        std::string dst = dst_dir + "/" + base;
        ensureDir(std::filesystem::path(dst).parent_path().string());
        if (!writeFile(dst, buffer)) {
            return createJsonResponse(false, std::string("Failed to write file: ")+dst, "");
        }
        std::ostringstream data; data << "{\"filepath\":\"" << dst << "\",\"size\":" << buffer.size() << "}";
        return createJsonResponse(true, "Index file uploaded", data.str());
    } catch(const std::exception& e) {
        return createJsonResponse(false, std::string("Error: ")+e.what(), "");
    }
}

std::string StorageApi::handleUploadIndexZip(const std::map<std::string, std::string>& params) {
    try {
        auto ds_it = params.find("dataset_id");
        if (ds_it != params.end() && !ds_it->second.empty()) {
            m_storage_service->setActiveDataset(ds_it->second);
        }
        auto filename_it = params.find("filename");
        auto content_b64_it = params.find("content_base64");
        if (filename_it == params.end() || content_b64_it == params.end()) {
            return createJsonResponse(false, "Missing filename or content_base64", "");
        }

        std::vector<uint8_t> zip_bytes;
        if (!decodeBase64(content_b64_it->second, zip_bytes)) {
            return createJsonResponse(false, "Failed to decode base64", "");
        }

        std::string dsid = m_storage_service->getActiveDataset();
        std::string uploads_root = std::string("/tmp/sto_uploads") + (dsid.empty() ? "" : ("/" + dsid));
        ensureDir(uploads_root);
        std::string zip_path = uploads_root + "/" + filename_it->second;
        if (!writeFile(zip_path, zip_bytes)) {
            return createJsonResponse(false, "Failed to write zip file", "");
        }

        std::string extracted_dir = uploads_root + "/index_zip_extract";
        std::error_code ec; std::filesystem::remove_all(extracted_dir, ec);
        if (!extractZip(zip_path, extracted_dir)) {
            return createJsonResponse(false, "Failed to extract zip", "");
        }

        size_t copied = 0, skipped = 0;
        std::string dst_dir = dsJoin(m_storage_path, dsid) + "/data";
        ensureDir(dst_dir);
        for (const auto& entry : std::filesystem::recursive_directory_iterator(extracted_dir)) {
            if (!entry.is_regular_file()) continue;
            std::vector<uint8_t> content;
            if (!readFile(entry.path().string(), content)) { skipped++; continue; }
            std::string base = entry.path().filename().string();
            if (base.empty()) { skipped++; continue; }
            std::string dst = dst_dir + "/" + base;
            if (!writeFile(dst, content)) { skipped++; continue; }
            copied++;
        }

        std::filesystem::remove_all(extracted_dir, ec);

        std::ostringstream data;
        data << "{\"uploaded\":" << copied << ",\"skipped\":" << skipped << "}";
        return createJsonResponse(true, "Index zip processed", data.str());
    } catch(const std::exception& e) {
        return createJsonResponse(false, std::string("Error: ")+e.what(), "");
    }
}

std::string StorageApi::handleUploadMappingCsv(const std::map<std::string, std::string>& params) {
    try {
        auto ds_it = params.find("dataset_id");
        if (ds_it != params.end() && !ds_it->second.empty()) {
            m_storage_service->setActiveDataset(ds_it->second);
        }
        std::vector<uint8_t> buf;
        auto c_b64 = params.find("content_base64");
        auto c_txt = params.find("content");
        if (c_b64 != params.end()) {
            if (!decodeBase64(c_b64->second, buf)) {
                return createJsonResponse(false, "Failed to decode base64 content", "");
            }
        } else if (c_txt != params.end()) {
            const std::string& s = c_txt->second; buf.assign(s.begin(), s.end());
        } else {
            return createJsonResponse(false, "Missing content parameter", "");
    }

        std::string dsid = m_storage_service->getActiveDataset();
        std::string out = dsJoin(m_storage_path, dsid) + "/document_index.csv";
        std::filesystem::path p(out);
        std::error_code ec; std::filesystem::create_directories(p.parent_path(), ec);
        if (!writeFile(out, buf)) {
            return createJsonResponse(false, std::string("Failed to write mapping csv: ") + out, "");
        }

        bool has_header = false;
        {
            std::string s(buf.begin(), buf.end());
            if (s.find("Generated_File") != std::string::npos && s.find("Original_File") != std::string::npos) {
                has_header = true;
            }
        }
        std::ostringstream data; data << "{\"path\":\"" << out << "\",\"size\":" << buf.size() << ",\"has_header\":" << (has_header?"true":"false") << "}";
        return createJsonResponse(true, "mapping csv uploaded", data.str());
    } catch(const std::exception& e) {
        return createJsonResponse(false, std::string("Error: ")+e.what(), "");
    }
}


std::string StorageApi::handleUploadDatasetZip(const std::map<std::string, std::string>& params) {
    try {
        auto t0_all = std::chrono::steady_clock::now();
        auto ds_it = params.find("dataset_id");
        if (ds_it != params.end() && !ds_it->second.empty()) {
            m_storage_service->setActiveDataset(ds_it->second);
        }
        bool sync_plain = false;
        auto sp_it = params.find("sync_plain");
        if (sp_it != params.end()) {
            std::string v = sp_it->second; for (auto& c: v) c = (char)tolower(c);
            if (v == "1" || v == "true" || v == "yes") sync_plain = true;
        }
        auto filename_it = params.find("filename");
        auto content_b64_it = params.find("content_base64");
        if (filename_it == params.end() || content_b64_it == params.end()) {
            return createJsonResponse(false, "Missing filename or content_base64", "");
        }
        std::vector<uint8_t> zip_bytes; if (!decodeBase64(content_b64_it->second, zip_bytes))
            return createJsonResponse(false, "base64 decode failed", "");
        std::string dsid2 = m_storage_service->getActiveDataset();
        std::string ds_root = dsJoin(m_storage_path, dsid2);
        std::string uploads_root = std::string("/tmp/sto_uploads") + (dsid2.empty() ? "" : ("/" + dsid2));
        ensureDir(uploads_root);
        std::string zip_path = uploads_root + "/" + filename_it->second;
        if (!writeFile(zip_path, zip_bytes)) return createJsonResponse(false, "write zip failed", "");
        std::string extracted_dir = uploads_root + "/extracted";
        std::error_code ec_rm; std::filesystem::remove_all(extracted_dir, ec_rm);
        if (!extractZip(zip_path, extracted_dir)) return createJsonResponse(false, "unzip failed", "");
        std::vector<uint8_t> key_raw; if (!readFile(m_dec_key_path, key_raw))
            return createJsonResponse(false, "read key failed", "");
        std::vector<uint8_t> key32; sha256(key_raw, key32);
        std::string ds_dec_dir = ds_root + "/dec_data";
        std::string ds_map_csv = ds_root + "/document_index.csv";
        ensureDir(ds_dec_dir);
        ensureDir(std::filesystem::path(ds_map_csv).parent_path().string());
        std::ofstream csv(ds_map_csv, std::ios::binary);
        if (!csv.is_open()) return createJsonResponse(false, "open mapping csv failed", "");
        csv << "Generated_File,Original_File,Category\n";
        std::string ds_data_dir = ds_root + "/data";
        if (sync_plain) {
            ensureDir(ds_data_dir);
            for (auto& e : std::filesystem::directory_iterator(ds_data_dir)) {
            if (e.is_regular_file()) {
                auto name = e.path().filename().string();
                std::string low = name; std::transform(low.begin(), low.end(), low.begin(), ::tolower);
                if (low.rfind("doc", 0) == 0 && low.size() > 4 && low.substr(low.size()-4) == ".txt") {
                    std::error_code ec; std::filesystem::remove(e.path(), ec);
                    }
                }
            }
        }
        size_t enc_cnt = 0, skip_cnt = 0;
        long long enc_us_acc = 0; 
        for (auto& entry : std::filesystem::recursive_directory_iterator(extracted_dir)) {
            if (!entry.is_regular_file()) continue;
            std::string full = entry.path().string();
            std::vector<uint8_t> plain; if (!readFile(full, plain)) { skip_cnt++; continue; }
            if (plain.empty()) { skip_cnt++; continue; }
            std::vector<uint8_t> ivct;
            auto e0 = std::chrono::steady_clock::now();
            if (!aes256CbcEncrypt(key32, plain, ivct)) { skip_cnt++; continue; }
            auto e1 = std::chrono::steady_clock::now();
            enc_us_acc += std::chrono::duration_cast<std::chrono::microseconds>(e1 - e0).count();
            std::string rel = relativePath(extracted_dir, full);
            std::string out_rel = rel + ".enc";
            std::string out_full = ds_dec_dir + "/" + out_rel;
            ensureDir(std::filesystem::path(out_full).parent_path().string());
            if (!writeFile(out_full, ivct)) { skip_cnt++; continue; }
            std::string base = entry.path().filename().string();
            std::string base_lower = base; std::transform(base_lower.begin(), base_lower.end(), base_lower.begin(), ::tolower);
            std::string doc_id;
            if (base_lower.rfind("doc", 0) == 0) {
                std::string digits; for (size_t i=3;i<base_lower.size();++i){ char c=base_lower[i]; if (c>='0'&&c<='9') digits.push_back(c); else { if (base_lower.substr(i)==".txt") break; digits.clear(); break; } }
                if (!digits.empty()) doc_id = std::string("doc") + digits + ".txt";
            }
            if (doc_id.empty()) {
                bool ok=true; std::string digits; for(char c:base_lower){ if(c>='0'&&c<='9')digits.push_back(c); else if(c=='.'&&base_lower.substr(base_lower.size()-4)==".txt") break; else {ok=false;break;} }
                if (ok && !digits.empty()) doc_id = std::string("doc") + digits + ".txt";
            }
            if (doc_id.empty()) {
                if (base_lower.size()>=4 && base_lower.substr(base_lower.size()-4)==".txt") doc_id = base;
                else doc_id = base + ".txt";
            }
            std::string category = ""; auto rel_path = std::filesystem::path(rel); if (rel_path.has_parent_path() && !rel_path.parent_path().empty()) category = (*rel_path.begin()).string();
            csv << doc_id << "," << out_rel << "," << category << "\n";
            enc_cnt++;
            if (sync_plain) {
                std::string plain_out = ds_data_dir + "/" + doc_id;
            writeFile(plain_out, plain);
            }
        }
        csv.close();
        auto t1_all = std::chrono::steady_clock::now();
        (void)t0_all; (void)t1_all; 
        m_last_encrypt_ms = (long long)(enc_us_acc / 1000);
        std::ostringstream data; data << "{\"encrypted\":" << enc_cnt << ",\"skipped\":" << skip_cnt << ",\"mapping\":\"" << ds_map_csv << "\"}";
        return createJsonResponse(true, "dataset processed", data.str());
    } catch(const std::exception& e) {
        return createJsonResponse(false, std::string("Error: ")+e.what(), "");
    }
}

std::string StorageApi::handleMapDocIds(const std::map<std::string, std::string>& params) {
    try {
        std::vector<std::string> ids;
        auto it = params.find("doc_ids");
        if (it != params.end()) {
            ids = split(it->second, ',');
        } else {
            auto jt = params.find("doc_ids_json");
            if (jt != params.end()) {
                std::string s = jt->second;
                if (!s.empty() && s.front()=='[' && s.back()==']') s = s.substr(1, s.size()-2);
                std::istringstream iss(s); std::string item;
                while (std::getline(iss, item, ',')) {
                    item.erase(std::remove(item.begin(), item.end(), '"'), item.end());
                    item.erase(std::remove(item.begin(), item.end(), ' '), item.end());
                    if (!item.empty()) ids.push_back(item);
                }
            }
        }
        if (ids.empty()) return createJsonResponse(false, "missing doc_ids", "");

        auto ds_it = params.find("dataset_id");
        if (ds_it != params.end() && !ds_it->second.empty()) {
            m_storage_service->setActiveDataset(ds_it->second);
        }
        std::string dsid = m_storage_service->getActiveDataset();
        std::string ds_root = dsJoin(m_storage_path, dsid);
        std::string map_csv = ds_root + "/document_index.csv";
        std::vector<uint8_t> buf; if (!readFile(map_csv, buf)) return createJsonResponse(false, "mapping csv not found", "");
        std::string csv(buf.begin(), buf.end());
        std::unordered_map<std::string, std::string> map;
        {
            std::istringstream iss(csv); std::string line; bool header=true;
            while (std::getline(iss, line)) {
                if (line.empty()) continue;
                if (header) { header=false; continue; }
                size_t c1 = line.find(','); if (c1==std::string::npos) continue;
                size_t c2 = line.find(',', c1+1);
                std::string k = line.substr(0, c1);
                std::string v = (c2==std::string::npos) ? line.substr(c1+1) : line.substr(c1+1, c2-(c1+1));
                auto trimq = [](std::string& x){ x.erase(std::remove(x.begin(), x.end(), '"'), x.end()); while(!x.empty()&&(x.back()=='\r'||x.back()=='\n'||x.back()==' ')) x.pop_back(); while(!x.empty()&&(x.front()==' ')) x.erase(x.begin()); };
                trimq(k); trimq(v);
                if (!k.empty() && !v.empty()) map[k]=v;
            }
        }
        std::ostringstream arr; arr << "["; bool first=true;
        for (const auto& id : ids) {
            auto it2 = map.find(id);
            std::string rel = (it2==map.end()) ? std::string("") : it2->second;
            std::string full = rel;
            if (!rel.empty() && rel[0] != '/') full = ds_root + "/dec_data/" + rel;
            bool exist = (!full.empty() && std::filesystem::exists(full));
            if (!first) arr << ",";
            first=false;
            arr << "{\"doc_id\":\"" << id << "\",\"mapped_path\":\"" << rel << "\",\"exists\":" << (exist?"true":"false") << "}";
        }
        arr << "]";
        return createJsonResponse(true, "mapped", arr.str());
    } catch(const std::exception& e) {
        return createJsonResponse(false, std::string("Error: ")+e.what(), "");
    }
}

std::string StorageApi::handleSetEncryptMs(const std::map<std::string, std::string>& params) {
    try {
        auto it = params.find("encrypt_ms");
        if (it == params.end()) {
            auto it2 = params.find("ms");
            if (it2 == params.end()) {
                return createJsonResponse(false, "Missing encrypt_ms parameter", "");
            } else {
                long long v = 0; try { v = std::stoll(it2->second); } catch(...) { v = 0; }
                m_last_encrypt_ms = (v < 0 ? 0 : v);
                return createJsonResponse(true, "encrypt_ms set", std::string("{\"encrypt_ms\":"+std::to_string(m_last_encrypt_ms)+"}"));
            }
        }
        long long v = 0; try { v = std::stoll(it->second); } catch(...) { v = 0; }
        m_last_encrypt_ms = (v < 0 ? 0 : v);
        return createJsonResponse(true, "encrypt_ms set", std::string("{\"encrypt_ms\":"+std::to_string(m_last_encrypt_ms)+"}"));
    } catch(const std::exception& e) {
        return createJsonResponse(false, std::string("Error: ")+e.what(), "");
        }
}

static uint64_t sumDirBytes(const std::string& dir) {
        namespace fs = std::filesystem;
            uint64_t total = 0;
    try {
        if (!fs::exists(dir)) return 0;
        for (auto& p : fs::recursive_directory_iterator(dir)) {
            try { if (fs::is_regular_file(p.path())) total += (uint64_t)fs::file_size(p.path()); } catch(...) {}
                }
    } catch(...) {}
            return total;
}

#if 0
static uint64_t sumIndexRootDocTxt(const std::string& root) { return 0; }
#endif

std::string StorageApi::handleStorageUsage(const std::map<std::string, std::string>& params) {
    try {
        auto ds_it = params.find("dataset_id");
        if (ds_it != params.end() && !ds_it->second.empty()) {
            m_storage_service->setActiveDataset(ds_it->second);
        }
        std::string dsid = m_storage_service->getActiveDataset();
        std::string root = dsJoin(m_storage_path, dsid);
        std::string idxDir = root + "/index";
        std::string idxEncDir = root + "/index_enc";
        std::string docDir = root + "/data";
        uint64_t idx_bytes = sumDirBytes(idxDir);
        double index_dir_mb = (double)idx_bytes / (1024.0*1024.0);
        uint64_t idxenc_bytes = sumDirBytes(idxEncDir);
        double index_enc_mb = (double)idxenc_bytes / (1024.0*1024.0);
        uint64_t cipher_bytes = sumDirBytes(root + "/dec_data");
        auto lim_it = params.find("doc_limit");
        if (lim_it != params.end()) {
            int n = 0; try { n = std::stoi(lim_it->second); } catch(...) { n = 0; }
            if (n > 0) {
                namespace fs = std::filesystem;
                struct Item { long num; uint64_t sz; };
                std::vector<Item> items;
                try {
                    std::string decDir = root + "/dec_data";
                    if (fs::exists(decDir)){
                        for (auto& p: fs::recursive_directory_iterator(decDir)){
                            if (!p.is_regular_file()) continue;
                            auto name = p.path().filename().string();
                    std::string low = name; std::transform(low.begin(), low.end(), low.begin(), ::tolower);
                            if (low.rfind("doc", 0) == 0){
                                std::string digits;
                                for (size_t i=3;i<low.size();++i){ char c=low[i]; if (c>='0'&&c<='9') digits.push_back(c); else break; }
                                if (!digits.empty()){
                                    long num = 0; try { num = std::stol(digits); } catch(...) { num = 0; }
                                    uint64_t sz = 0; try { sz = (uint64_t)fs::file_size(p.path()); } catch(...) { sz = 0; }
                                    items.push_back({num, sz});
                                }
                            }
                        }
                    }
                } catch(...){}
                std::sort(items.begin(), items.end(), [](const Item&a, const Item&b){ return a.num < b.num; });
                uint64_t lim_bytes = 0; for (size_t i=0;i<items.size() && (int)i<n; ++i) lim_bytes += items[i].sz;
                if (lim_bytes > 0) cipher_bytes = lim_bytes; 
                    }
                }
        double cipher_mb    = (double)cipher_bytes / (1024.0*1024.0);
        std::ostringstream data;
        data << "{\"dataset_id\":\"" << dsid << "\","
             << "\"index_dir_mb\":" << index_dir_mb << ","
             << "\"index_enc_mb\":" << index_enc_mb << ","
             << "\"cipher_mb\":" << cipher_mb << "}";
        return createJsonResponse(true, "storage usage", data.str());
    } catch (const std::exception& e) {
        return createJsonResponse(false, std::string("Error: ")+e.what(), "");
    }
}

std::string StorageApi::handleDatasets(const std::map<std::string, std::string>& params) {
    (void)params;
    try {
        namespace fs = std::filesystem;
        std::vector<std::string> ids;
        std::string dsRoot = m_storage_path;
        if (fs::exists(dsRoot) && fs::is_directory(dsRoot)) {
            for (auto& p : fs::directory_iterator(dsRoot)) {
                try { if (p.is_directory()) ids.push_back(p.path().filename().string()); } catch(...) {}
            }
        }
        std::ostringstream arr; arr << "[";
        for (size_t i=0;i<ids.size();++i){ if(i)arr<<","; arr << "\""<<ids[i]<<"\""; }
        arr << "]";
        return createJsonResponse(true, "datasets", arr.str());
    } catch(const std::exception& e) {
        return createJsonResponse(false, std::string("Error: ")+e.what(), "");
    }
}


