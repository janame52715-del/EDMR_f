#include "Enclave_t.h"

#include "sgx_trts.h" /* for sgx_ocalloc, sgx_is_outside_enclave */
#include "sgx_lfence.h" /* for sgx_lfence */

#include <errno.h>
#include <mbusafecrt.h> /* for memcpy_s etc */
#include <stdlib.h> /* for malloc/free etc */

#define CHECK_REF_POINTER(ptr, siz) do {	\
	if (!(ptr) || ! sgx_is_outside_enclave((ptr), (siz)))	\
		return SGX_ERROR_INVALID_PARAMETER;\
} while (0)

#define CHECK_UNIQUE_POINTER(ptr, siz) do {	\
	if ((ptr) && ! sgx_is_outside_enclave((ptr), (siz)))	\
		return SGX_ERROR_INVALID_PARAMETER;\
} while (0)

#define CHECK_ENCLAVE_POINTER(ptr, siz) do {	\
	if ((ptr) && ! sgx_is_within_enclave((ptr), (siz)))	\
		return SGX_ERROR_INVALID_PARAMETER;\
} while (0)

#define ADD_ASSIGN_OVERFLOW(a, b) (	\
	((a) += (b)) < (b)	\
)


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

static sgx_status_t SGX_CDECL sgx_execute_computation(void* pms)
{
	CHECK_REF_POINTER(pms, sizeof(ms_execute_computation_t));
	//
	// fence after pointer checks
	//
	sgx_lfence();
	ms_execute_computation_t* ms = SGX_CAST(ms_execute_computation_t*, pms);
	ms_execute_computation_t __in_ms;
	if (memcpy_s(&__in_ms, sizeof(ms_execute_computation_t), ms, sizeof(ms_execute_computation_t))) {
		return SGX_ERROR_UNEXPECTED;
	}
	sgx_status_t status = SGX_SUCCESS;
	const char* _tmp_document_id = __in_ms.ms_document_id;
	size_t _tmp_doc_id_len = __in_ms.ms_doc_id_len;
	size_t _len_document_id = _tmp_doc_id_len;
	char* _in_document_id = NULL;
	const char* _tmp_document_content = __in_ms.ms_document_content;
	size_t _tmp_content_len = __in_ms.ms_content_len;
	size_t _len_document_content = _tmp_content_len;
	char* _in_document_content = NULL;
	const char* _tmp_parameters = __in_ms.ms_parameters;
	size_t _tmp_params_len = __in_ms.ms_params_len;
	size_t _len_parameters = _tmp_params_len;
	char* _in_parameters = NULL;
	char* _tmp_result_data = __in_ms.ms_result_data;
	size_t _tmp_result_len = __in_ms.ms_result_len;
	size_t _len_result_data = _tmp_result_len;
	char* _in_result_data = NULL;
	double* _tmp_accuracy = __in_ms.ms_accuracy;
	size_t _len_accuracy = sizeof(double);
	double* _in_accuracy = NULL;
	double* _tmp_confidence = __in_ms.ms_confidence;
	size_t _len_confidence = sizeof(double);
	double* _in_confidence = NULL;

	CHECK_UNIQUE_POINTER(_tmp_document_id, _len_document_id);
	CHECK_UNIQUE_POINTER(_tmp_document_content, _len_document_content);
	CHECK_UNIQUE_POINTER(_tmp_parameters, _len_parameters);
	CHECK_UNIQUE_POINTER(_tmp_result_data, _len_result_data);
	CHECK_UNIQUE_POINTER(_tmp_accuracy, _len_accuracy);
	CHECK_UNIQUE_POINTER(_tmp_confidence, _len_confidence);

	//
	// fence after pointer checks
	//
	sgx_lfence();

	if (_tmp_document_id != NULL && _len_document_id != 0) {
		if ( _len_document_id % sizeof(*_tmp_document_id) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_document_id = (char*)malloc(_len_document_id);
		if (_in_document_id == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_document_id, _len_document_id, _tmp_document_id, _len_document_id)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_document_content != NULL && _len_document_content != 0) {
		if ( _len_document_content % sizeof(*_tmp_document_content) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_document_content = (char*)malloc(_len_document_content);
		if (_in_document_content == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_document_content, _len_document_content, _tmp_document_content, _len_document_content)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_parameters != NULL && _len_parameters != 0) {
		if ( _len_parameters % sizeof(*_tmp_parameters) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_parameters = (char*)malloc(_len_parameters);
		if (_in_parameters == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_parameters, _len_parameters, _tmp_parameters, _len_parameters)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_result_data != NULL && _len_result_data != 0) {
		if ( _len_result_data % sizeof(*_tmp_result_data) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_result_data = (char*)malloc(_len_result_data)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_result_data, 0, _len_result_data);
	}
	if (_tmp_accuracy != NULL && _len_accuracy != 0) {
		if ( _len_accuracy % sizeof(*_tmp_accuracy) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_accuracy = (double*)malloc(_len_accuracy)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_accuracy, 0, _len_accuracy);
	}
	if (_tmp_confidence != NULL && _len_confidence != 0) {
		if ( _len_confidence % sizeof(*_tmp_confidence) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_confidence = (double*)malloc(_len_confidence)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_confidence, 0, _len_confidence);
	}
	execute_computation((const char*)_in_document_id, _tmp_doc_id_len, (const char*)_in_document_content, _tmp_content_len, __in_ms.ms_computation_type, (const char*)_in_parameters, _tmp_params_len, _in_result_data, _tmp_result_len, _in_accuracy, _in_confidence);
	if (_in_result_data) {
		if (memcpy_verw_s(_tmp_result_data, _len_result_data, _in_result_data, _len_result_data)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_accuracy) {
		if (memcpy_verw_s(_tmp_accuracy, _len_accuracy, _in_accuracy, _len_accuracy)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_confidence) {
		if (memcpy_verw_s(_tmp_confidence, _len_confidence, _in_confidence, _len_confidence)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}

err:
	if (_in_document_id) free(_in_document_id);
	if (_in_document_content) free(_in_document_content);
	if (_in_parameters) free(_in_parameters);
	if (_in_result_data) free(_in_result_data);
	if (_in_accuracy) free(_in_accuracy);
	if (_in_confidence) free(_in_confidence);
	return status;
}

static sgx_status_t SGX_CDECL sgx_get_computation_statistics(void* pms)
{
	CHECK_REF_POINTER(pms, sizeof(ms_get_computation_statistics_t));
	//
	// fence after pointer checks
	//
	sgx_lfence();
	ms_get_computation_statistics_t* ms = SGX_CAST(ms_get_computation_statistics_t*, pms);
	ms_get_computation_statistics_t __in_ms;
	if (memcpy_s(&__in_ms, sizeof(ms_get_computation_statistics_t), ms, sizeof(ms_get_computation_statistics_t))) {
		return SGX_ERROR_UNEXPECTED;
	}
	sgx_status_t status = SGX_SUCCESS;
	char* _tmp_statistics = __in_ms.ms_statistics;
	size_t _tmp_stats_size = __in_ms.ms_stats_size;
	size_t _len_statistics = _tmp_stats_size;
	char* _in_statistics = NULL;

	CHECK_UNIQUE_POINTER(_tmp_statistics, _len_statistics);

	//
	// fence after pointer checks
	//
	sgx_lfence();

	if (_tmp_statistics != NULL && _len_statistics != 0) {
		if ( _len_statistics % sizeof(*_tmp_statistics) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_statistics = (char*)malloc(_len_statistics)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_statistics, 0, _len_statistics);
	}
	get_computation_statistics(_in_statistics, _tmp_stats_size);
	if (_in_statistics) {
		if (memcpy_verw_s(_tmp_statistics, _len_statistics, _in_statistics, _len_statistics)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}

err:
	if (_in_statistics) free(_in_statistics);
	return status;
}

static sgx_status_t SGX_CDECL sgx_initialize_computation_engine(void* pms)
{
	sgx_status_t status = SGX_SUCCESS;
	if (pms != NULL) return SGX_ERROR_INVALID_PARAMETER;
	initialize_computation_engine();
	return status;
}

static sgx_status_t SGX_CDECL sgx_get_supported_types(void* pms)
{
	CHECK_REF_POINTER(pms, sizeof(ms_get_supported_types_t));
	//
	// fence after pointer checks
	//
	sgx_lfence();
	ms_get_supported_types_t* ms = SGX_CAST(ms_get_supported_types_t*, pms);
	ms_get_supported_types_t __in_ms;
	if (memcpy_s(&__in_ms, sizeof(ms_get_supported_types_t), ms, sizeof(ms_get_supported_types_t))) {
		return SGX_ERROR_UNEXPECTED;
	}
	sgx_status_t status = SGX_SUCCESS;
	char* _tmp_types = __in_ms.ms_types;
	size_t _tmp_types_size = __in_ms.ms_types_size;
	size_t _len_types = _tmp_types_size;
	char* _in_types = NULL;

	CHECK_UNIQUE_POINTER(_tmp_types, _len_types);

	//
	// fence after pointer checks
	//
	sgx_lfence();

	if (_tmp_types != NULL && _len_types != 0) {
		if ( _len_types % sizeof(*_tmp_types) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_types = (char*)malloc(_len_types)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_types, 0, _len_types);
	}
	get_supported_types(_in_types, _tmp_types_size);
	if (_in_types) {
		if (memcpy_verw_s(_tmp_types, _len_types, _in_types, _len_types)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}

err:
	if (_in_types) free(_in_types);
	return status;
}

static sgx_status_t SGX_CDECL sgx_get_computation_parameters(void* pms)
{
	CHECK_REF_POINTER(pms, sizeof(ms_get_computation_parameters_t));
	//
	// fence after pointer checks
	//
	sgx_lfence();
	ms_get_computation_parameters_t* ms = SGX_CAST(ms_get_computation_parameters_t*, pms);
	ms_get_computation_parameters_t __in_ms;
	if (memcpy_s(&__in_ms, sizeof(ms_get_computation_parameters_t), ms, sizeof(ms_get_computation_parameters_t))) {
		return SGX_ERROR_UNEXPECTED;
	}
	sgx_status_t status = SGX_SUCCESS;
	char* _tmp_parameters = __in_ms.ms_parameters;
	size_t _tmp_params_size = __in_ms.ms_params_size;
	size_t _len_parameters = _tmp_params_size;
	char* _in_parameters = NULL;

	CHECK_UNIQUE_POINTER(_tmp_parameters, _len_parameters);

	//
	// fence after pointer checks
	//
	sgx_lfence();

	if (_tmp_parameters != NULL && _len_parameters != 0) {
		if ( _len_parameters % sizeof(*_tmp_parameters) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_parameters = (char*)malloc(_len_parameters)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_parameters, 0, _len_parameters);
	}
	get_computation_parameters(__in_ms.ms_computation_type, _in_parameters, _tmp_params_size);
	if (_in_parameters) {
		if (memcpy_verw_s(_tmp_parameters, _len_parameters, _in_parameters, _len_parameters)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}

err:
	if (_in_parameters) free(_in_parameters);
	return status;
}

SGX_EXTERNC const struct {
	size_t nr_ecall;
	struct {void* ecall_addr; uint8_t is_priv; uint8_t is_switchless;} ecall_table[5];
} g_ecall_table = {
	5,
	{
		{(void*)(uintptr_t)sgx_execute_computation, 0, 0},
		{(void*)(uintptr_t)sgx_get_computation_statistics, 0, 0},
		{(void*)(uintptr_t)sgx_initialize_computation_engine, 0, 0},
		{(void*)(uintptr_t)sgx_get_supported_types, 0, 0},
		{(void*)(uintptr_t)sgx_get_computation_parameters, 0, 0},
	}
};

SGX_EXTERNC const struct {
	size_t nr_ocall;
	uint8_t entry_table[9][5];
} g_dyn_entry_table = {
	9,
	{
		{0, 0, 0, 0, 0, },
		{0, 0, 0, 0, 0, },
		{0, 0, 0, 0, 0, },
		{0, 0, 0, 0, 0, },
		{0, 0, 0, 0, 0, },
		{0, 0, 0, 0, 0, },
		{0, 0, 0, 0, 0, },
		{0, 0, 0, 0, 0, },
		{0, 0, 0, 0, 0, },
	}
};


sgx_status_t SGX_CDECL ocall_print_string(const char* str, size_t len)
{
	sgx_status_t status = SGX_SUCCESS;
	size_t _len_str = len;

	ms_ocall_print_string_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_ocall_print_string_t);
	void *__tmp = NULL;


	CHECK_ENCLAVE_POINTER(str, _len_str);

	if (ADD_ASSIGN_OVERFLOW(ocalloc_size, (str != NULL) ? _len_str : 0))
		return SGX_ERROR_INVALID_PARAMETER;

	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_ocall_print_string_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_ocall_print_string_t));
	ocalloc_size -= sizeof(ms_ocall_print_string_t);

	if (str != NULL) {
		if (memcpy_verw_s(&ms->ms_str, sizeof(const char*), &__tmp, sizeof(const char*))) {
			sgx_ocfree();
			return SGX_ERROR_UNEXPECTED;
		}
		if (_len_str % sizeof(*str) != 0) {
			sgx_ocfree();
			return SGX_ERROR_INVALID_PARAMETER;
		}
		if (memcpy_verw_s(__tmp, ocalloc_size, str, _len_str)) {
			sgx_ocfree();
			return SGX_ERROR_UNEXPECTED;
		}
		__tmp = (void *)((size_t)__tmp + _len_str);
		ocalloc_size -= _len_str;
	} else {
		ms->ms_str = NULL;
	}

	if (memcpy_verw_s(&ms->ms_len, sizeof(ms->ms_len), &len, sizeof(len))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	status = sgx_ocall(0, ms);

	if (status == SGX_SUCCESS) {
	}
	sgx_ocfree();
	return status;
}

sgx_status_t SGX_CDECL ocall_get_time(uint64_t* time)
{
	sgx_status_t status = SGX_SUCCESS;
	size_t _len_time = sizeof(uint64_t);

	ms_ocall_get_time_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_ocall_get_time_t);
	void *__tmp = NULL;

	void *__tmp_time = NULL;

	CHECK_ENCLAVE_POINTER(time, _len_time);

	if (ADD_ASSIGN_OVERFLOW(ocalloc_size, (time != NULL) ? _len_time : 0))
		return SGX_ERROR_INVALID_PARAMETER;

	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_ocall_get_time_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_ocall_get_time_t));
	ocalloc_size -= sizeof(ms_ocall_get_time_t);

	if (time != NULL) {
		if (memcpy_verw_s(&ms->ms_time, sizeof(uint64_t*), &__tmp, sizeof(uint64_t*))) {
			sgx_ocfree();
			return SGX_ERROR_UNEXPECTED;
		}
		__tmp_time = __tmp;
		if (_len_time % sizeof(*time) != 0) {
			sgx_ocfree();
			return SGX_ERROR_INVALID_PARAMETER;
		}
		memset_verw(__tmp_time, 0, _len_time);
		__tmp = (void *)((size_t)__tmp + _len_time);
		ocalloc_size -= _len_time;
	} else {
		ms->ms_time = NULL;
	}

	status = sgx_ocall(1, ms);

	if (status == SGX_SUCCESS) {
		if (time) {
			if (memcpy_s((void*)time, _len_time, __tmp_time, _len_time)) {
				sgx_ocfree();
				return SGX_ERROR_UNEXPECTED;
			}
		}
	}
	sgx_ocfree();
	return status;
}

sgx_status_t SGX_CDECL ocall_log_error(const char* error, size_t len)
{
	sgx_status_t status = SGX_SUCCESS;
	size_t _len_error = len;

	ms_ocall_log_error_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_ocall_log_error_t);
	void *__tmp = NULL;


	CHECK_ENCLAVE_POINTER(error, _len_error);

	if (ADD_ASSIGN_OVERFLOW(ocalloc_size, (error != NULL) ? _len_error : 0))
		return SGX_ERROR_INVALID_PARAMETER;

	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_ocall_log_error_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_ocall_log_error_t));
	ocalloc_size -= sizeof(ms_ocall_log_error_t);

	if (error != NULL) {
		if (memcpy_verw_s(&ms->ms_error, sizeof(const char*), &__tmp, sizeof(const char*))) {
			sgx_ocfree();
			return SGX_ERROR_UNEXPECTED;
		}
		if (_len_error % sizeof(*error) != 0) {
			sgx_ocfree();
			return SGX_ERROR_INVALID_PARAMETER;
		}
		if (memcpy_verw_s(__tmp, ocalloc_size, error, _len_error)) {
			sgx_ocfree();
			return SGX_ERROR_UNEXPECTED;
		}
		__tmp = (void *)((size_t)__tmp + _len_error);
		ocalloc_size -= _len_error;
	} else {
		ms->ms_error = NULL;
	}

	if (memcpy_verw_s(&ms->ms_len, sizeof(ms->ms_len), &len, sizeof(len))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	status = sgx_ocall(2, ms);

	if (status == SGX_SUCCESS) {
	}
	sgx_ocfree();
	return status;
}

sgx_status_t SGX_CDECL ocall_save_result(const char* result, size_t len)
{
	sgx_status_t status = SGX_SUCCESS;
	size_t _len_result = len;

	ms_ocall_save_result_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_ocall_save_result_t);
	void *__tmp = NULL;


	CHECK_ENCLAVE_POINTER(result, _len_result);

	if (ADD_ASSIGN_OVERFLOW(ocalloc_size, (result != NULL) ? _len_result : 0))
		return SGX_ERROR_INVALID_PARAMETER;

	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_ocall_save_result_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_ocall_save_result_t));
	ocalloc_size -= sizeof(ms_ocall_save_result_t);

	if (result != NULL) {
		if (memcpy_verw_s(&ms->ms_result, sizeof(const char*), &__tmp, sizeof(const char*))) {
			sgx_ocfree();
			return SGX_ERROR_UNEXPECTED;
		}
		if (_len_result % sizeof(*result) != 0) {
			sgx_ocfree();
			return SGX_ERROR_INVALID_PARAMETER;
		}
		if (memcpy_verw_s(__tmp, ocalloc_size, result, _len_result)) {
			sgx_ocfree();
			return SGX_ERROR_UNEXPECTED;
		}
		__tmp = (void *)((size_t)__tmp + _len_result);
		ocalloc_size -= _len_result;
	} else {
		ms->ms_result = NULL;
	}

	if (memcpy_verw_s(&ms->ms_len, sizeof(ms->ms_len), &len, sizeof(len))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	status = sgx_ocall(3, ms);

	if (status == SGX_SUCCESS) {
	}
	sgx_ocfree();
	return status;
}

sgx_status_t SGX_CDECL sgx_oc_cpuidex(int cpuinfo[4], int leaf, int subleaf)
{
	sgx_status_t status = SGX_SUCCESS;
	size_t _len_cpuinfo = 4 * sizeof(int);

	ms_sgx_oc_cpuidex_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_sgx_oc_cpuidex_t);
	void *__tmp = NULL;

	void *__tmp_cpuinfo = NULL;

	CHECK_ENCLAVE_POINTER(cpuinfo, _len_cpuinfo);

	if (ADD_ASSIGN_OVERFLOW(ocalloc_size, (cpuinfo != NULL) ? _len_cpuinfo : 0))
		return SGX_ERROR_INVALID_PARAMETER;

	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_sgx_oc_cpuidex_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_sgx_oc_cpuidex_t));
	ocalloc_size -= sizeof(ms_sgx_oc_cpuidex_t);

	if (cpuinfo != NULL) {
		if (memcpy_verw_s(&ms->ms_cpuinfo, sizeof(int*), &__tmp, sizeof(int*))) {
			sgx_ocfree();
			return SGX_ERROR_UNEXPECTED;
		}
		__tmp_cpuinfo = __tmp;
		if (_len_cpuinfo % sizeof(*cpuinfo) != 0) {
			sgx_ocfree();
			return SGX_ERROR_INVALID_PARAMETER;
		}
		memset_verw(__tmp_cpuinfo, 0, _len_cpuinfo);
		__tmp = (void *)((size_t)__tmp + _len_cpuinfo);
		ocalloc_size -= _len_cpuinfo;
	} else {
		ms->ms_cpuinfo = NULL;
	}

	if (memcpy_verw_s(&ms->ms_leaf, sizeof(ms->ms_leaf), &leaf, sizeof(leaf))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	if (memcpy_verw_s(&ms->ms_subleaf, sizeof(ms->ms_subleaf), &subleaf, sizeof(subleaf))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	status = sgx_ocall(4, ms);

	if (status == SGX_SUCCESS) {
		if (cpuinfo) {
			if (memcpy_s((void*)cpuinfo, _len_cpuinfo, __tmp_cpuinfo, _len_cpuinfo)) {
				sgx_ocfree();
				return SGX_ERROR_UNEXPECTED;
			}
		}
	}
	sgx_ocfree();
	return status;
}

sgx_status_t SGX_CDECL sgx_thread_wait_untrusted_event_ocall(int* retval, const void* self)
{
	sgx_status_t status = SGX_SUCCESS;

	ms_sgx_thread_wait_untrusted_event_ocall_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_sgx_thread_wait_untrusted_event_ocall_t);
	void *__tmp = NULL;


	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_sgx_thread_wait_untrusted_event_ocall_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_sgx_thread_wait_untrusted_event_ocall_t));
	ocalloc_size -= sizeof(ms_sgx_thread_wait_untrusted_event_ocall_t);

	if (memcpy_verw_s(&ms->ms_self, sizeof(ms->ms_self), &self, sizeof(self))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	status = sgx_ocall(5, ms);

	if (status == SGX_SUCCESS) {
		if (retval) {
			if (memcpy_s((void*)retval, sizeof(*retval), &ms->ms_retval, sizeof(ms->ms_retval))) {
				sgx_ocfree();
				return SGX_ERROR_UNEXPECTED;
			}
		}
	}
	sgx_ocfree();
	return status;
}

sgx_status_t SGX_CDECL sgx_thread_set_untrusted_event_ocall(int* retval, const void* waiter)
{
	sgx_status_t status = SGX_SUCCESS;

	ms_sgx_thread_set_untrusted_event_ocall_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_sgx_thread_set_untrusted_event_ocall_t);
	void *__tmp = NULL;


	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_sgx_thread_set_untrusted_event_ocall_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_sgx_thread_set_untrusted_event_ocall_t));
	ocalloc_size -= sizeof(ms_sgx_thread_set_untrusted_event_ocall_t);

	if (memcpy_verw_s(&ms->ms_waiter, sizeof(ms->ms_waiter), &waiter, sizeof(waiter))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	status = sgx_ocall(6, ms);

	if (status == SGX_SUCCESS) {
		if (retval) {
			if (memcpy_s((void*)retval, sizeof(*retval), &ms->ms_retval, sizeof(ms->ms_retval))) {
				sgx_ocfree();
				return SGX_ERROR_UNEXPECTED;
			}
		}
	}
	sgx_ocfree();
	return status;
}

sgx_status_t SGX_CDECL sgx_thread_setwait_untrusted_events_ocall(int* retval, const void* waiter, const void* self)
{
	sgx_status_t status = SGX_SUCCESS;

	ms_sgx_thread_setwait_untrusted_events_ocall_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_sgx_thread_setwait_untrusted_events_ocall_t);
	void *__tmp = NULL;


	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_sgx_thread_setwait_untrusted_events_ocall_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_sgx_thread_setwait_untrusted_events_ocall_t));
	ocalloc_size -= sizeof(ms_sgx_thread_setwait_untrusted_events_ocall_t);

	if (memcpy_verw_s(&ms->ms_waiter, sizeof(ms->ms_waiter), &waiter, sizeof(waiter))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	if (memcpy_verw_s(&ms->ms_self, sizeof(ms->ms_self), &self, sizeof(self))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	status = sgx_ocall(7, ms);

	if (status == SGX_SUCCESS) {
		if (retval) {
			if (memcpy_s((void*)retval, sizeof(*retval), &ms->ms_retval, sizeof(ms->ms_retval))) {
				sgx_ocfree();
				return SGX_ERROR_UNEXPECTED;
			}
		}
	}
	sgx_ocfree();
	return status;
}

sgx_status_t SGX_CDECL sgx_thread_set_multiple_untrusted_events_ocall(int* retval, const void** waiters, size_t total)
{
	sgx_status_t status = SGX_SUCCESS;
	size_t _len_waiters = total * sizeof(void*);

	ms_sgx_thread_set_multiple_untrusted_events_ocall_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_sgx_thread_set_multiple_untrusted_events_ocall_t);
	void *__tmp = NULL;


	CHECK_ENCLAVE_POINTER(waiters, _len_waiters);

	if (ADD_ASSIGN_OVERFLOW(ocalloc_size, (waiters != NULL) ? _len_waiters : 0))
		return SGX_ERROR_INVALID_PARAMETER;

	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_sgx_thread_set_multiple_untrusted_events_ocall_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_sgx_thread_set_multiple_untrusted_events_ocall_t));
	ocalloc_size -= sizeof(ms_sgx_thread_set_multiple_untrusted_events_ocall_t);

	if (waiters != NULL) {
		if (memcpy_verw_s(&ms->ms_waiters, sizeof(const void**), &__tmp, sizeof(const void**))) {
			sgx_ocfree();
			return SGX_ERROR_UNEXPECTED;
		}
		if (_len_waiters % sizeof(*waiters) != 0) {
			sgx_ocfree();
			return SGX_ERROR_INVALID_PARAMETER;
		}
		if (memcpy_verw_s(__tmp, ocalloc_size, waiters, _len_waiters)) {
			sgx_ocfree();
			return SGX_ERROR_UNEXPECTED;
		}
		__tmp = (void *)((size_t)__tmp + _len_waiters);
		ocalloc_size -= _len_waiters;
	} else {
		ms->ms_waiters = NULL;
	}

	if (memcpy_verw_s(&ms->ms_total, sizeof(ms->ms_total), &total, sizeof(total))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	status = sgx_ocall(8, ms);

	if (status == SGX_SUCCESS) {
		if (retval) {
			if (memcpy_s((void*)retval, sizeof(*retval), &ms->ms_retval, sizeof(ms->ms_retval))) {
				sgx_ocfree();
				return SGX_ERROR_UNEXPECTED;
			}
		}
	}
	sgx_ocfree();
	return status;
}

