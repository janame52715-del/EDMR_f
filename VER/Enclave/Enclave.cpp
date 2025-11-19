#include "Enclave.h"
#include "sgx_tcrypto.h"
#include <algorithm>

static std::string toHex(const unsigned char* data, size_t len) {
    static const char* hex = "0123456789abcdef";
    std::string out;
    out.resize(len * 2);
    for (size_t i = 0; i < len; ++i) {
        unsigned char c = data[i];
        out[2 * i]     = hex[(c >> 4) & 0xF];
        out[2 * i + 1] = hex[c & 0xF];
    }
    return out;
}

Core& Core::instance() { static Core g; return g; }

std::string Core::sha256(const std::string& s) {
    sgx_sha256_hash_t hash{};
    sgx_status_t st = sgx_sha256_msg(reinterpret_cast<const uint8_t*>(s.data()),
                                     static_cast<uint32_t>(s.size()),
                                     &hash);
    if (st != SGX_SUCCESS) {
        // 返回空串以表示失败（上层会按验证失败处理）
        return std::string();
    }
    return toHex(reinterpret_cast<const unsigned char*>(hash), sizeof(hash));
}
std::string Core::hDo(const std::string& s){ return sha256(std::string("DO:")+s); }
std::string Core::hDu(const std::string& s){ return sha256(std::string("DU:")+s); }
std::string Core::hN(const std::string& l,const std::string& r){ return sha256(std::string("N:")+l+r); }

MerkleTree Core::build(const std::vector<std::string>& leaves_hex, const std::vector<std::string>& raw) {
    MerkleTree t; if (leaves_hex.empty()) return t;
    t.layers.push_back(leaves_hex); t.leaves_raw = raw;
    std::vector<std::string> cur = leaves_hex;
    while (cur.size()>1) {
        std::vector<std::string> next;
        for (size_t i=0;i<cur.size();i+=2){
            if (i+1<cur.size()) next.push_back(hN(cur[i], cur[i+1]));
            else next.push_back(hN(cur[i], cur[i]));
        }
        t.layers.push_back(next); cur.swap(next);
    }
    return t;
}
bool Core::findIndex(const std::vector<std::string>& a, const std::string& t, size_t& idx) {
    for (size_t i=0;i<a.size();++i) {
        if (a[i]==t){
            idx=i;
            return true;
        }
    }
    return false;
}

bool Core::registerDo(const std::string& do_id, const std::vector<std::string>& dus,
                      long& build_us, std::string& do_root, std::string& set_root) {
    std::vector<std::string> leaf_hex; leaf_hex.reserve(dus.size());
    for (const auto& d: dus) leaf_hex.push_back(hDu(d));
    MerkleTree du_tree = build(leaf_hex, dus);
    do_to_tree_[do_id] = std::move(du_tree);
    do_root = do_to_tree_[do_id].rootHex();
    // rebuild DO set
    std::vector<std::string> do_ids; do_ids.reserve(do_to_tree_.size());
    for (const auto& kv: do_to_tree_) do_ids.push_back(kv.first);
    std::sort(do_ids.begin(), do_ids.end());
    std::vector<std::string> do_hex; do_hex.reserve(do_ids.size());
    for (const auto& d: do_ids) do_hex.push_back(hDo(d));
    do_set_tree_ = build(do_hex, do_ids);
    set_root = do_set_tree_.rootHex();
    build_us = 0; // 计时改由 App 侧测量
    total_reg_++; // 平均耗时留空/为0
    return true;
}

bool Core::verifyDo(const std::string& do_id, long& verify_us) {
    if (do_set_tree_.layers.empty()) { verify_us=0; return false; }
    std::string cur = hDo(do_id); size_t idx=0;
    if (!findIndex(do_set_tree_.layers.front(), cur, idx)) { verify_us=0; return false; }
    for (size_t level=0; level+1<do_set_tree_.layers.size(); ++level){
        const auto& layer = do_set_tree_.layers[level];
        size_t sib = (idx%2==0)?idx+1:idx-1;
        std::string s = (sib<layer.size())?layer[sib]:layer[idx];
        cur = (idx%2==0)? hN(layer[idx], s) : hN(s, layer[idx]);
        idx/=2;
    }
    bool ok = (cur == do_set_tree_.rootHex());
    verify_us = 0; // 计时改由 App 侧测量
    total_vdo_++;
    return ok;
}

bool Core::verifyDu(const std::string& do_id, const std::string& du_id, long& verify_us) {
    auto it = do_to_tree_.find(do_id); if (it==do_to_tree_.end()){ verify_us=0; return false; }
    const MerkleTree& t = it->second;
    std::string cur = hDu(du_id); size_t idx=0;
    if (t.layers.empty() || !findIndex(t.layers.front(), cur, idx)) { verify_us=0; return false; }
    for (size_t level=0; level+1<t.layers.size(); ++level){
        const auto& layer = t.layers[level];
        size_t sib = (idx%2==0)?idx+1:idx-1;
        std::string s = (sib<layer.size())?layer[sib]:layer[idx];
        cur = (idx%2==0)? hN(layer[idx], s) : hN(s, layer[idx]);
        idx/=2;
    }
    bool ok = (cur == t.rootHex());
    verify_us = 0; // 计时改由 App 侧测量
    total_vdu_++;
    return ok;
}

std::string Core::rootDoSet() const { return do_set_tree_.rootHex(); }
std::map<std::string,std::string> Core::stats() const {
    std::map<std::string,std::string> s;
    s["total_registers"] = std::to_string(total_reg_);
    s["total_verify_do"] = std::to_string(total_vdo_);
    s["total_verify_du"] = std::to_string(total_vdu_);
    s["avg_register_us"] = std::to_string(avg_reg_us_);
    s["avg_verify_do_us"] = std::to_string(avg_vdo_us_);
    s["avg_verify_du_us"] = std::to_string(avg_vdu_us_);
    s["do_set_root"] = do_set_tree_.rootHex();
    return s;
}

long Core::duTreeStorageBytes(const std::string& do_id) const {
    long total = 0;
    auto it = do_to_tree_.find(do_id);
    if (it == do_to_tree_.end()) return 0;
    const MerkleTree& t = it->second;
    // 所有层的节点哈希（hex 字符串，64 字符）
    for (const auto& layer : t.layers) {
        total += (long)(layer.size()) * 64;
    }
    // 叶子原始字符串
    for (const auto& s : t.leaves_raw) {
        total += (long)s.size();
    }
    return total; // 返回字节数（按 char 计）
}

void Core::benchVerify(const std::string& do_id, int rounds){
    if (rounds <= 0) return;
    auto it = do_to_tree_.find(do_id);
    if (it == do_to_tree_.end()) return;
    const MerkleTree& t = it->second;
    if (t.leaves_raw.empty()) return;
    long us=0;
    for (int i=0;i<rounds;i++){
        const std::string& du = t.leaves_raw[(size_t)i % t.leaves_raw.size()];
        (void)verifyDu(do_id, du, us);
    }
}

extern "C" {
void ecall_register_do(const char* do_id, const char* du_csv, char* do_root_hex, size_t do_root_size, char* do_set_root_hex, size_t do_set_root_size, long* build_us){
    std::vector<std::string> dus;
    if (du_csv){
        // 手动解析 CSV（逗号分隔），避免使用 iostream
        const char* p = du_csv;
        std::string cur;
        while (*p){
            char c = *p++;
            if (c == ','){
                if (!cur.empty()) { dus.push_back(cur); cur.clear(); }
            } else {
                cur.push_back(c);
            }
        }
        if (!cur.empty()) dus.push_back(cur);
    }
    std::string root_do, root_set;
    long us=0; Core::instance().registerDo(do_id?do_id:"", dus, us, root_do, root_set);
    if (do_root_hex && do_root_size>0){ std::string x=root_do; if (x.size()>=do_root_size) x.resize(do_root_size-1); std::copy(x.begin(), x.end(), do_root_hex); do_root_hex[x.size()] = 0; }
    if (do_set_root_hex && do_set_root_size>0){ std::string x=root_set; if (x.size()>=do_set_root_size) x.resize(do_set_root_size-1); std::copy(x.begin(), x.end(), do_set_root_hex); do_set_root_hex[x.size()] = 0; }
    if (build_us) *build_us = us;
}
void ecall_get_do_set_root(char* root_hex, size_t root_size){
    if (!root_hex || root_size==0) return;
    std::string r = Core::instance().rootDoSet();
    if (r.size()>=root_size) r.resize(root_size-1);
    std::copy(r.begin(), r.end(), root_hex);
    root_hex[r.size()] = 0;
}
void ecall_get_statistics(char* stats, size_t stats_size){
    if (!stats || stats_size==0) return;
    auto s = Core::instance().stats();
    // 手写拼接 k=v; 格式，避免使用 ostringstream
    std::string out;
    out.reserve(256);
    bool first = true;
    for (const auto& kv : s){
        if (!first) out.push_back(';');
        first = false;
        out.append(kv.first);
        out.push_back('=');
        out.append(kv.second);
    }
    if (out.size()>=stats_size) out.resize(stats_size-1);
    std::copy(out.begin(), out.end(), stats);
    stats[out.size()] = 0;
}
void ecall_verify_do(const char* do_id, long* verify_us, int* ok){
    long us=0; bool res = Core::instance().verifyDo(do_id?do_id:"", us); if (verify_us) *verify_us = us; if (ok) *ok = (res?1:0);
}
void ecall_verify_du(const char* do_id, const char* du_id, long* verify_us, int* ok){
    long us=0; bool res = Core::instance().verifyDu(do_id?do_id:"", du_id?du_id:"", us); if (verify_us) *verify_us = us; if (ok) *ok = (res?1:0);
}
void ecall_get_du_tree_storage(const char* do_id, long* bytes){
    long b = Core::instance().duTreeStorageBytes(do_id?do_id:"");
    if (bytes) *bytes = b;
}
void ecall_bench_verify(const char* do_id, int rounds){
    if (!do_id || rounds <= 0) return;
    Core::instance().benchVerify(do_id, rounds);
}
}



