#ifndef ENCLAVE_U_H__
#define ENCLAVE_U_H__

#include <stdint.h>
#include <wchar.h>
#include <stddef.h>
#include <string.h>
#include "sgx_edger8r.h" /* for sgx_status_t etc. */


#include <stdlib.h> /* for size_t */

#define SGX_CAST(type, item) ((type)(item))

#ifdef __cplusplus
extern "C" {
#endif

#ifndef OCALL_PRINT_STRING_DEFINED__
#define OCALL_PRINT_STRING_DEFINED__
void SGX_UBRIDGE(SGX_NOCONVENTION, ocall_print_string, (const char* str, size_t len));
#endif
#ifndef OCALL_GET_TIME_DEFINED__
#define OCALL_GET_TIME_DEFINED__
void SGX_UBRIDGE(SGX_NOCONVENTION, ocall_get_time, (uint64_t* time));
#endif
#ifndef OCALL_LOG_ERROR_DEFINED__
#define OCALL_LOG_ERROR_DEFINED__
void SGX_UBRIDGE(SGX_NOCONVENTION, ocall_log_error, (const char* error, size_t len));
#endif
#ifndef OCALL_SAVE_RESULT_DEFINED__
#define OCALL_SAVE_RESULT_DEFINED__
void SGX_UBRIDGE(SGX_NOCONVENTION, ocall_save_result, (const char* result, size_t len));
#endif
#ifndef SGX_OC_CPUIDEX_DEFINED__
#define SGX_OC_CPUIDEX_DEFINED__
void SGX_UBRIDGE(SGX_CDECL, sgx_oc_cpuidex, (int cpuinfo[4], int leaf, int subleaf));
#endif
#ifndef SGX_THREAD_WAIT_UNTRUSTED_EVENT_OCALL_DEFINED__
#define SGX_THREAD_WAIT_UNTRUSTED_EVENT_OCALL_DEFINED__
int SGX_UBRIDGE(SGX_CDECL, sgx_thread_wait_untrusted_event_ocall, (const void* self));
#endif
#ifndef SGX_THREAD_SET_UNTRUSTED_EVENT_OCALL_DEFINED__
#define SGX_THREAD_SET_UNTRUSTED_EVENT_OCALL_DEFINED__
int SGX_UBRIDGE(SGX_CDECL, sgx_thread_set_untrusted_event_ocall, (const void* waiter));
#endif
#ifndef SGX_THREAD_SETWAIT_UNTRUSTED_EVENTS_OCALL_DEFINED__
#define SGX_THREAD_SETWAIT_UNTRUSTED_EVENTS_OCALL_DEFINED__
int SGX_UBRIDGE(SGX_CDECL, sgx_thread_setwait_untrusted_events_ocall, (const void* waiter, const void* self));
#endif
#ifndef SGX_THREAD_SET_MULTIPLE_UNTRUSTED_EVENTS_OCALL_DEFINED__
#define SGX_THREAD_SET_MULTIPLE_UNTRUSTED_EVENTS_OCALL_DEFINED__
int SGX_UBRIDGE(SGX_CDECL, sgx_thread_set_multiple_untrusted_events_ocall, (const void** waiters, size_t total));
#endif

sgx_status_t execute_computation(sgx_enclave_id_t eid, const char* document_id, size_t doc_id_len, const char* document_content, size_t content_len, int computation_type, const char* parameters, size_t params_len, char* result_data, size_t result_len, double* accuracy, double* confidence);
sgx_status_t get_computation_statistics(sgx_enclave_id_t eid, char* statistics, size_t stats_size);
sgx_status_t initialize_computation_engine(sgx_enclave_id_t eid);
sgx_status_t get_supported_types(sgx_enclave_id_t eid, char* types, size_t types_size);
sgx_status_t get_computation_parameters(sgx_enclave_id_t eid, int computation_type, char* parameters, size_t params_size);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif
