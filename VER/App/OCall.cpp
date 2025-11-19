#include <cstdio>
extern "C" {
    void ocall_print_string(const char* str) {
        if (str) { std::fputs(str, stderr); std::fflush(stderr); }
    }
}



