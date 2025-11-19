#include "VerifyService.h"
#include "sgx_urts.h"
#include "Enclave_u.h"
#include <sstream>
#include <algorithm>
#include <iostream>
#include <chrono>

static std::string joinCSV(const std::vector<std::string>& v) {
    std::ostringstream os; for (size_t i=0;i<v.size();++i){ if(i) os<<","; os<<v[i]; } return os.str();
}

VerifyService::VerifyService() {}
VerifyService::~VerifyService() { destroyEnclave(); }

bool VerifyService::ensureEnclave() {
    if (m_enclave_created) return true;
    sgx_launch_token_t token = {0}; int updated = 0;
    sgx_enclave_id_t id = 0;

    // 兼容多路径查找 enclave.signed.so
    const char* candidates[] = {
        "enclave.signed.so",
        "./enclave.signed.so",
        "Enclave/enclave.signed.so",
        "./Enclave/enclave.signed.so"
    };
    sgx_status_t st = SGX_ERROR_UNEXPECTED;
    for (const char* p : candidates) {
        st = sgx_create_enclave(p, SGX_DEBUG_FLAG, &token, &updated, &id, nullptr);
        if (st == SGX_SUCCESS) break;
    }
    if (st != SGX_SUCCESS) {
        // 打印一次错误码，便于排障（如未执行 make sign、文件路径不对、权限问题等）
        std::cerr << "[VER] sgx_create_enclave failed, status=" << std::hex << (int)st << std::dec << std::endl;
        return false;
    }
    m_enclave_id = (unsigned long long)id; m_enclave_created = true; return true;
}
void VerifyService::destroyEnclave() {
    if (m_enclave_created) {
        sgx_destroy_enclave((sgx_enclave_id_t)m_enclave_id);
        m_enclave_created = false; m_enclave_id = 0;
    }
}

bool VerifyService::registerDoWithDus(const std::string& do_id, const std::vector<std::string>& du_ids,
                                      long& build_us, std::string& do_root_hex, std::string& do_set_root_hex) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!ensureEnclave()) return false;
    char do_root[65] = {0}; char set_root[65] = {0};
    long us = 0;
    std::string du_csv = joinCSV(du_ids);
    auto t0 = std::chrono::high_resolution_clock::now();
    sgx_status_t st = ecall_register_do((sgx_enclave_id_t)m_enclave_id,
                                        do_id.c_str(), du_csv.c_str(),
                                        do_root, sizeof(do_root),
                                        set_root, sizeof(set_root),
                                        &us);
    auto t1 = std::chrono::high_resolution_clock::now();
    if (st != SGX_SUCCESS) {
        std::cerr << "[VER] ecall_register_do failed, status=0x" << std::hex << (int)st << std::dec << std::endl;
        return false;
    }
    build_us = (long)std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
    do_root_hex = do_root; do_set_root_hex = set_root; return true;
}

bool VerifyService::verifyDo(const std::string& do_id, long& verify_us) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!ensureEnclave()) return false;
    long us=0; int ok=0;
    auto t0 = std::chrono::high_resolution_clock::now();
    sgx_status_t st = ecall_verify_do((sgx_enclave_id_t)m_enclave_id, do_id.c_str(), &us, &ok);
    auto t1 = std::chrono::high_resolution_clock::now();
    if (st != SGX_SUCCESS) {
        std::cerr << "[VER] ecall_verify_do failed, status=0x" << std::hex << (int)st << std::dec << std::endl;
        return false;
    }
    verify_us = (long)std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
    return ok!=0;
}

bool VerifyService::verifyDu(const std::string& do_id, const std::string& du_id, long& verify_us) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!ensureEnclave()) return false;
    long us=0; int ok=0;
    auto t0 = std::chrono::high_resolution_clock::now();
    sgx_status_t st = ecall_verify_du((sgx_enclave_id_t)m_enclave_id, do_id.c_str(), du_id.c_str(), &us, &ok);
    auto t1 = std::chrono::high_resolution_clock::now();
    if (st != SGX_SUCCESS) {
        std::cerr << "[VER] ecall_verify_du failed, status=0x" << std::hex << (int)st << std::dec << std::endl;
        return false;
    }
    verify_us = (long)std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
    return ok!=0;
}

std::string VerifyService::getDoSetRoot() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!ensureEnclave()) return "";
    char root[65]={0};
    (void)ecall_get_do_set_root((sgx_enclave_id_t)m_enclave_id, root, sizeof(root));
    return std::string(root);
}

std::map<std::string,std::string> VerifyService::getStatistics() {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::map<std::string,std::string> s;
    if (!ensureEnclave()) return s;
    char buf[1024]={0};
    if (ecall_get_statistics((sgx_enclave_id_t)m_enclave_id, buf, sizeof(buf)) == SGX_SUCCESS) {
        // 简单解析 k=v; 形式
        std::string str(buf);
        size_t start=0;
        while (start<str.size()) {
            size_t sep = str.find('=', start); if (sep==std::string::npos) break;
            size_t end = str.find(';', sep); std::string k=str.substr(start, sep-start); std::string v=str.substr(sep+1, (end==std::string::npos?str.size():end)-(sep+1));
            s[k]=v; if (end==std::string::npos) break; start = end+1;
        }
    }
    return s;
}

bool VerifyService::getDuTreeStorageBytes(const std::string& do_id, long& bytes) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!ensureEnclave()) return false;
    long b = 0;
    if (ecall_get_du_tree_storage((sgx_enclave_id_t)m_enclave_id, do_id.c_str(), &b) != SGX_SUCCESS) return false;
    bytes = b;
    return true;
}

bool VerifyService::benchVerify(const std::string& do_id, int rounds, long& total_us) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!ensureEnclave()) return false;
    auto t0 = std::chrono::high_resolution_clock::now();
    sgx_status_t st = ecall_bench_verify((sgx_enclave_id_t)m_enclave_id, do_id.c_str(), rounds);
    auto t1 = std::chrono::high_resolution_clock::now();
    if (st != SGX_SUCCESS) {
        std::cerr << "[VER] ecall_bench_verify failed, status=0x" << std::hex << (int)st << std::dec << std::endl;
        return false;
    }
    total_us = (long)std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
    return true;
}


