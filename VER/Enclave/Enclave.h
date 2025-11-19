#ifndef VER_ENCLAVE_H
#define VER_ENCLAVE_H

#include <string>
#include <vector>
#include <map>
#include <unordered_map>

struct MerkleTree {
    std::vector<std::vector<std::string>> layers;
    std::vector<std::string> leaves_raw;
    std::string rootHex() const { return layers.empty()||layers.back().empty() ? "" : layers.back()[0]; }
};

class Core {
public:
    static Core& instance();
    bool registerDo(const std::string& do_id, const std::vector<std::string>& dus,
                    long& build_us, std::string& do_root, std::string& set_root);
    bool verifyDo(const std::string& do_id, long& verify_us);
    bool verifyDu(const std::string& do_id, const std::string& du_id, long& verify_us);
    std::string rootDoSet() const;
    std::map<std::string,std::string> stats() const;
    long duTreeStorageBytes(const std::string& do_id) const;
    void benchVerify(const std::string& do_id, int rounds);
private:
    Core() = default;
    // state
    std::unordered_map<std::string, MerkleTree> do_to_tree_;
    MerkleTree do_set_tree_;
    long total_reg_ = 0, total_vdo_ = 0, total_vdu_ = 0;
    long long avg_reg_us_ = 0, avg_vdo_us_ = 0, avg_vdu_us_ = 0;
    // helpers
    static std::string sha256(const std::string& s);
    static std::string hDo(const std::string& s);
    static std::string hDu(const std::string& s);
    static std::string hN(const std::string& l, const std::string& r);
    static MerkleTree build(const std::vector<std::string>& leaves_hex, const std::vector<std::string>& raw);
    static bool findIndex(const std::vector<std::string>& a, const std::string& t, size_t& idx);
};

extern "C" {
    void ecall_register_do(const char* do_id, const char* du_csv, char* do_root_hex, size_t do_root_size, char* do_set_root_hex, size_t do_set_root_size, long* build_us);
    void ecall_get_do_set_root(char* root_hex, size_t root_size);
    void ecall_get_statistics(char* stats, size_t stats_size);
    void ecall_verify_do(const char* do_id, long* verify_us, int* ok);
    void ecall_verify_du(const char* do_id, const char* du_id, long* verify_us, int* ok);
}

#endif



