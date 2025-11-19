#include "Enclave_u.h"
#include <errno.h>

typedef struct ms_execute_computation_t {
	const char* ms_document_id;
	size_t ms_doc_id_len;
	const char* ms_document_content;
	size_t ms_content_len;
	int ms_computation_type;
	const char* ms_parameters;
	size_t ms_params_len;
	char* ms_result_data;
	size_t ms_result_len;
	double* ms_accuracy;
	double* ms_confidence;
} ms_execute_computation_t;

typedef struct ms_get_computation_statistics_t {
	char* ms_statistics;
	size_t ms_stats_size;
} ms_get_computation_statistics_t;

typedef struct ms_get_supported_types_t {
	char* ms_types;
	size_t ms_types_size;
} ms_get_supported_types_t;

typedef struct ms_get_computation_parameters_t {
	int ms_computation_type;
	char* ms_parameters;
	size_t ms_params_size;
} ms_get_computation_parameters_t;

typedef struct ms_ocall_print_string_t {
	const char* ms_str;
	size_t ms_len;
} ms_ocall_print_string_t;

typedef struct ms_ocall_get_time_t {
	uint64_t* ms_time;
} ms_ocall_get_time_t;

typedef struct ms_ocall_log_error_t {
	const char* ms_error;
	size_t ms_len;
} ms_ocall_log_error_t;

typedef struct ms_ocall_save_result_t {
	const char* ms_result;
	size_t ms_len;
} ms_ocall_save_result_t;

typedef struct ms_sgx_oc_cpuidex_t {
	int* ms_cpuinfo;
	int ms_leaf;
	int ms_subleaf;
} ms_sgx_oc_cpuidex_t;

typedef struct ms_sgx_thread_wait_untrusted_event_ocall_t {
	int ms_retval;
	const void* ms_self;
} ms_sgx_thread_wait_untrusted_event_ocall_t;

typedef struct ms_sgx_thread_set_untrusted_event_ocall_t {
	int ms_retval;
	const void* ms_waiter;
} ms_sgx_thread_set_untrusted_event_ocall_t;

typedef struct ms_sgx_thread_setwait_untrusted_events_ocall_t {
	int ms_retval;
	const void* ms_waiter;
	const void* ms_self;
} ms_sgx_thread_setwait_untrusted_events_ocall_t;

typedef struct ms_sgx_thread_set_multiple_untrusted_events_ocall_t {
	int ms_retval;
	const void** ms_waiters;
	size_t ms_total;
} ms_sgx_thread_set_multiple_untrusted_events_ocall_t;

static sgx_status_t SGX_CDECL Enclave_ocall_print_string(void* pms)
{
	ms_ocall_print_string_t* ms = SGX_CAST(ms_ocall_print_string_t*, pms);
	ocall_print_string(ms->ms_str, ms->ms_len);

	return SGX_SUCCESS;
}

static sgx_status_t SGX_CDECL Enclave_ocall_get_time(void* pms)
{
	ms_ocall_get_time_t* ms = SGX_CAST(ms_ocall_get_time_t*, pms);
	ocall_get_time(ms->ms_time);

	return SGX_SUCCESS;
}

static sgx_status_t SGX_CDECL Enclave_ocall_log_error(void* pms)
{
	ms_ocall_log_error_t* ms = SGX_CAST(ms_ocall_log_error_t*, pms);
	ocall_log_error(ms->ms_error, ms->ms_len);

	return SGX_SUCCESS;
}

static sgx_status_t SGX_CDECL Enclave_ocall_save_result(void* pms)
{
	ms_ocall_save_result_t* ms = SGX_CAST(ms_ocall_save_result_t*, pms);
	ocall_save_result(ms->ms_result, ms->ms_len);

	return SGX_SUCCESS;
}

static sgx_status_t SGX_CDECL Enclave_sgx_oc_cpuidex(void* pms)
{
	ms_sgx_oc_cpuidex_t* ms = SGX_CAST(ms_sgx_oc_cpuidex_t*, pms);
	sgx_oc_cpuidex(ms->ms_cpuinfo, ms->ms_leaf, ms->ms_subleaf);

	return SGX_SUCCESS;
}

static sgx_status_t SGX_CDECL Enclave_sgx_thread_wait_untrusted_event_ocall(void* pms)
{
	ms_sgx_thread_wait_untrusted_event_ocall_t* ms = SGX_CAST(ms_sgx_thread_wait_untrusted_event_ocall_t*, pms);
	ms->ms_retval = sgx_thread_wait_untrusted_event_ocall(ms->ms_self);

	return SGX_SUCCESS;
}

static sgx_status_t SGX_CDECL Enclave_sgx_thread_set_untrusted_event_ocall(void* pms)
{
	ms_sgx_thread_set_untrusted_event_ocall_t* ms = SGX_CAST(ms_sgx_thread_set_untrusted_event_ocall_t*, pms);
	ms->ms_retval = sgx_thread_set_untrusted_event_ocall(ms->ms_waiter);

	return SGX_SUCCESS;
}

static sgx_status_t SGX_CDECL Enclave_sgx_thread_setwait_untrusted_events_ocall(void* pms)
{
	ms_sgx_thread_setwait_untrusted_events_ocall_t* ms = SGX_CAST(ms_sgx_thread_setwait_untrusted_events_ocall_t*, pms);
	ms->ms_retval = sgx_thread_setwait_untrusted_events_ocall(ms->ms_waiter, ms->ms_self);

	return SGX_SUCCESS;
}

static sgx_status_t SGX_CDECL Enclave_sgx_thread_set_multiple_untrusted_events_ocall(void* pms)
{
	ms_sgx_thread_set_multiple_untrusted_events_ocall_t* ms = SGX_CAST(ms_sgx_thread_set_multiple_untrusted_events_ocall_t*, pms);
	ms->ms_retval = sgx_thread_set_multiple_untrusted_events_ocall(ms->ms_waiters, ms->ms_total);

	return SGX_SUCCESS;
}

static const struct {
	size_t nr_ocall;
	void * table[9];
} ocall_table_Enclave = {
	9,
	{
		(void*)Enclave_ocall_print_string,
		(void*)Enclave_ocall_get_time,
		(void*)Enclave_ocall_log_error,
		(void*)Enclave_ocall_save_result,
		(void*)Enclave_sgx_oc_cpuidex,
		(void*)Enclave_sgx_thread_wait_untrusted_event_ocall,
		(void*)Enclave_sgx_thread_set_untrusted_event_ocall,
		(void*)Enclave_sgx_thread_setwait_untrusted_events_ocall,
		(void*)Enclave_sgx_thread_set_multiple_untrusted_events_ocall,
	}
};
sgx_status_t execute_computation(sgx_enclave_id_t eid, const char* document_id, size_t doc_id_len, const char* document_content, size_t content_len, int computation_type, const char* parameters, size_t params_len, char* result_data, size_t result_len, double* accuracy, double* confidence)
{
	sgx_status_t status;
	ms_execute_computation_t ms;
	ms.ms_document_id = document_id;
	ms.ms_doc_id_len = doc_id_len;
	ms.ms_document_content = document_content;
	ms.ms_content_len = content_len;
	ms.ms_computation_type = computation_type;
	ms.ms_parameters = parameters;
	ms.ms_params_len = params_len;
	ms.ms_result_data = result_data;
	ms.ms_result_len = result_len;
	ms.ms_accuracy = accuracy;
	ms.ms_confidence = confidence;
	status = sgx_ecall(eid, 0, &ocall_table_Enclave, &ms);
	return status;
}

sgx_status_t get_computation_statistics(sgx_enclave_id_t eid, char* statistics, size_t stats_size)
{
	sgx_status_t status;
	ms_get_computation_statistics_t ms;
	ms.ms_statistics = statistics;
	ms.ms_stats_size = stats_size;
	status = sgx_ecall(eid, 1, &ocall_table_Enclave, &ms);
	return status;
}

sgx_status_t initialize_computation_engine(sgx_enclave_id_t eid)
{
	sgx_status_t status;
	status = sgx_ecall(eid, 2, &ocall_table_Enclave, NULL);
	return status;
}

sgx_status_t get_supported_types(sgx_enclave_id_t eid, char* types, size_t types_size)
{
	sgx_status_t status;
	ms_get_supported_types_t ms;
	ms.ms_types = types;
	ms.ms_types_size = types_size;
	status = sgx_ecall(eid, 3, &ocall_table_Enclave, &ms);
	return status;
}

sgx_status_t get_computation_parameters(sgx_enclave_id_t eid, int computation_type, char* parameters, size_t params_size)
{
	sgx_status_t status;
	ms_get_computation_parameters_t ms;
	ms.ms_computation_type = computation_type;
	ms.ms_parameters = parameters;
	ms.ms_params_size = params_size;
	status = sgx_ecall(eid, 4, &ocall_table_Enclave, &ms);
	return status;
}

