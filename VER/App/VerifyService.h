#ifndef VER_VERIFY_SERVICE_H
#define VER_VERIFY_SERVICE_H

#include <string>
#include <vector>
#include <map>
#include <mutex>

// 轻薄封装：把核心（哈希/Merkle/验证）放进 Enclave，App 仅做 ECALL 调用与数据编解码
class VerifyService {
public:
    VerifyService();
    ~VerifyService();

    // 注册一个 DO 及其 DU 列表（构建 Merkle 树）
    bool registerDoWithDus(const std::string& do_id, const std::vector<std::string>& du_ids,
                           long& build_us, std::string& do_root_hex, std::string& do_set_root_hex);

    // 校验 DO 身份
    bool verifyDo(const std::string& do_id, long& verify_us);
    // 校验 DU 身份（隶属于某 DO）
    bool verifyDu(const std::string& do_id, const std::string& du_id, long& verify_us);

    // 获取根与统计
    std::string getDoSetRoot();
    std::map<std::string,std::string> getStatistics();

    // 计算某 DO 的 DU Merkle 树存储开销（字节，按 enclave 内部存储方式估算）
    bool getDuTreeStorageBytes(const std::string& do_id, long& bytes);

    // 在 Enclave 内循环执行多次验证，由 App 侧计时，减少 ECALL 开销影响
    bool benchVerify(const std::string& do_id, int rounds, long& total_us);

private:
    std::mutex m_mutex;
    bool m_enclave_created = false;
    unsigned long long m_enclave_id = 0; // sgx_enclave_id_t（用整型避免额外头）

    bool ensureEnclave();
    void destroyEnclave();
};

#endif

#ifndef VER_VERIFY_SERVICE_H
#define VER_VERIFY_SERVICE_H

#include <string>
#include <vector>
#include <map>
#include <mutex>

class VerifyService {
public:
	VerifyService();
	~VerifyService();

	// HTTP handlers
	std::string handleBuildTrees(const std::map<std::string,std::string>& params);
	std::string handleVerifyDo(const std::map<std::string,std::string>& params);
	std::string handleVerifyDu(const std::map<std::string,std::string>& params);
	std::string handleStatistics(const std::map<std::string,std::string>& params);

private:
	// Merkle helpers
	static std::vector<unsigned char> sha256(const std::vector<unsigned char>& in);
	static std::vector<unsigned char> sha256_concat(const std::vector<unsigned char>& left, const std::vector<unsigned char>& right);
	static std::vector<unsigned char> fromString(const std::string& s);
	static std::string toHex(const std::vector<unsigned char>& v);

	struct MerkleTree {
		std::vector<std::vector<unsigned char>> leaves; // 32B each
		std::vector<std::vector<unsigned char>> levels; // flattened roots per level not needed now
	};

	bool buildDoTree(const std::vector<std::string>& do_ids);
	bool buildDuTree(const std::string& do_id, const std::vector<std::string>& du_ids);
	bool genProof(const std::vector<std::vector<unsigned char>>& ordered_leaves, size_t idx,
			   std::vector<std::vector<unsigned char>>& siblings,
			   std::vector<int>& positions) const;

	// in-memory
	std::vector<unsigned char> m_root_do; // R_DO
	std::map<std::string, std::vector<unsigned char>> m_root_du_by_do; // H(DO)->R_i
	std::map<std::string, std::vector<std::vector<unsigned char>>> m_du_leaves_by_do; // H(DO)->ordered H(DU)
	std::vector<std::vector<unsigned char>> m_do_leaves; // ordered H(DO)
	mutable std::mutex m_mtx;

	// metrics
	long long m_last_build_ms = 0;
	long long m_total_verify = 0;
	long long m_last_verify_ms = 0;
};

#endif // VER_VERIFY_SERVICE_H



