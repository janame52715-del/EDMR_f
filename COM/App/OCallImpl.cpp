#include <cstdio>
#include <cstdint>
#include <string>
#include <ctime>

extern "C" {

void ocall_print_string(const char* str, size_t len) {
    if (str && len > 0) {
        fwrite(str, 1, len, stdout);
        fputc('\n', stdout);
    }
}

void ocall_get_time(uint64_t* time_out) {
    if (!time_out) return;
    *time_out = static_cast<uint64_t>(time(nullptr));
}

void ocall_log_error(const char* error, size_t len) {
    if (error && len > 0) {
        fwrite(error, 1, len, stderr);
        fputc('\n', stderr);
    }
}

void ocall_save_result(const char* result, size_t len) {
    if (!result || len == 0) return;
    // 简化实现：打印到stdout，生产可写文件或数据库
    fwrite(result, 1, len, stdout);
    fputc('\n', stdout);
}

}



