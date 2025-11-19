#include "Enclave_u.h"
#include <iostream>
#include <chrono>
#include <ctime>
#include <cstring>

// OCALL函数实现
extern "C" {
    void ocall_print_string(const char* str) {
        std::cerr << "[OCALL] print_string len=" << (str ? std::strlen(str) : 0) << std::endl;
        if (str) {
            std::cout << "[ENCLAVE] " << str << std::endl;
        }
    }
    
    uint64_t ocall_get_time() {
        uint64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()
        ).count();
        std::cerr << "[OCALL] get_time ms=" << now << std::endl;
        return now;
    }
    
    void ocall_log_error(const char* error) {
        std::cerr << "[OCALL] log_error: " << (error ? error : "") << std::endl;
        if (error) {
            std::cerr << "[ENCLAVE ERROR] " << error << std::endl;
        }
    }
}

