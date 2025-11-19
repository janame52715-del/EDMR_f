#ifndef ENCLAVE_T_H__
#define ENCLAVE_T_H__

#include <stdint.h>
#include <wchar.h>
#include <stddef.h>
#include "sgx_edger8r.h" /* for sgx_ocall etc. */


#include <stdlib.h> /* for size_t */

#define SGX_CAST(type, item) ((type)(item))

#ifdef __cplusplus
extern "C" {
#endif

void execute_computation(const char* document_id, size_t doc_id_len, const char* document_content, size_t content_len, int computation_type, const char* parameters, size_t params_len, char* result_data, size_t result_len, double* accuracy, double* confidence);
void get_computation_statistics(char* statistics, size_t stats_size);
void initialize_computation_engine(void);
void get_supported_types(char* types, size_t types_size);
void get_computation_parameters(int computation_type, char* parameters, size_t params_size);

sgx_status_t SGX_CDECL ocall_print_string(const char* str, size_t len);
sgx_status_t SGX_CDECL ocall_get_time(uint64_t* time);
sgx_status_t SGX_CDECL ocall_log_error(const char* error, size_t len);
sgx_status_t SGX_CDECL ocall_save_result(const char* result, size_t len);
sgx_status_t SGX_CDECL sgx_oc_cpuidex(int cpuinfo[4], int leaf, int subleaf);
sgx_status_t SGX_CDECL sgx_thread_wait_untrusted_event_ocall(int* retval, const void* self);
sgx_status_t SGX_CDECL sgx_thread_set_untrusted_event_ocall(int* retval, const void* waiter);
sgx_status_t SGX_CDECL sgx_thread_setwait_untrusted_events_ocall(int* retval, const void* waiter, const void* self);
sgx_status_t SGX_CDECL sgx_thread_set_multiple_untrusted_events_ocall(int* retval, const void** waiters, size_t total);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif
