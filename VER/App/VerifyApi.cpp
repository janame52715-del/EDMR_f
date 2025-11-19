#include "VerifyApi.h"
#include <sstream>
#include <algorithm>
#include <iomanip>
#include <cstdio>

VerifyApi::VerifyApi() {
    m_http = std::make_unique<HttpServer>();
    m_service = std::make_unique<VerifyService>();
}
VerifyApi::~VerifyApi() { stop(); }

bool VerifyApi::start(int port, const std::string& host) {
    m_http->setHandler([this](const std::string& method,
                              const std::string& path,
                              const std::map<std::string,std::string>& headers,
                              const std::string& body){
        (void)headers;
        return handle(method, path, headers, body);
    });
    return m_http->start(port, host);
}
void VerifyApi::stop() { if (m_http) m_http->stop(); }

std::string VerifyApi::ok(const std::string& data) {
    std::ostringstream r;
    r << "{\"success\":true,\"message\":\"OK\"";
    if (!data.empty()) r << ",\"data\":" << data;
    r << "}";
    return r.str();
}
std::string VerifyApi::err(const std::string& msg) {
    std::ostringstream r; r << "{\"success\":false,\"message\":\"" << escape(msg) << "\"}";
    return r.str();
}
std::string VerifyApi::escape(const std::string& s) {
    std::string o; o.reserve(s.size());
    for (char c: s) { if (c=='\"') o += '\\'; o += c; }
    return o;
}
std::string VerifyApi::jsonArray(const std::vector<std::string>& v) {
    std::ostringstream os; os << "[";
    for (size_t i=0;i<v.size();++i){ if(i) os<<","; os << "\"" << escape(v[i]) << "\""; }
    os << "]";
    return os.str();
}

static std::string getQuery(const std::string& path, const std::string& key) {
    size_t q = path.find('?'); if (q==std::string::npos) return "";
    std::string qs = path.substr(q+1);
    std::istringstream ss(qs); std::string kv;
    while (std::getline(ss, kv, '&')) {
        size_t e = kv.find('='); if (e==std::string::npos) continue;
        std::string k = kv.substr(0,e), v = kv.substr(e+1);
        if (k == key) return v;
    }
    return "";
}

std::string VerifyApi::handle(const std::string& method,
                              const std::string& path,
                              const std::map<std::string,std::string>& headers,
                              const std::string& body) {
    (void)headers;
    if (path.rfind("/register-do", 0) == 0 && method == "POST") {
        // body: do_id=...&du_ids=du1,du2,...
        std::string do_id, du_csv;
        {
            // 兼容表单或简单 JSON "do_id":"..","du_ids":["..",".."]
            size_t p = body.find("do_id="); if (p != std::string::npos) {
                size_t e = body.find('&', p); do_id = body.substr(p+6, e==std::string::npos?std::string::npos:e-(p+6));
                size_t p2 = body.find("du_ids=", e==std::string::npos?body.size():e);
                if (p2 != std::string::npos) {
                    size_t e2 = body.find('&', p2); du_csv = body.substr(p2+7, e2==std::string::npos?std::string::npos:e2-(p2+7));
                }
            }
            if (do_id.empty()) {
                size_t k = body.find("\"do_id\""); if (k!=std::string::npos){ size_t c=body.find(':',k); size_t q1=body.find('"',c); size_t q2=body.find('"',q1+1); if(q1!=std::string::npos&&q2!=std::string::npos) do_id = body.substr(q1+1,q2-q1-1); }
                size_t j = body.find("\"du_ids\""); if (j!=std::string::npos){ size_t b=body.find('[',j); size_t e=body.find(']',b); if(b!=std::string::npos&&e!=std::string::npos) du_csv = body.substr(b+1, e-b-1); }
            }
        }
        std::vector<std::string> du_ids;
        if (!du_csv.empty()) {
            std::istringstream ss(du_csv); std::string item;
            while (std::getline(ss, item, ',')) { item.erase(std::remove(item.begin(), item.end(), '\"'), item.end()); if(!item.empty()) du_ids.push_back(item); }
        }
        if (do_id.empty()) return err("missing do_id");
        long build_us=0; std::string do_root, do_set_root;
        if (!m_service->registerDoWithDus(do_id, du_ids, build_us, do_root, do_set_root)) return err("register failed");
        std::ostringstream data;
        data << "{\"do_id\":\"" << escape(do_id) << "\",\"do_root\":\"" << do_root << "\",\"do_set_root\":\"" << do_set_root << "\",\"build_us\":" << build_us << "}";
        return ok(data.str());
    }
    if (path.rfind("/verify-do", 0) == 0 && method == "GET") {
        std::string do_id = getQuery(path, "do_id");
        if (do_id.empty()) return err("missing do_id");
        long us=0; bool okv = m_service->verifyDo(do_id, us);
        std::ostringstream data; data << "{\"ok\":" << (okv?"true":"false") << ",\"verify_us\":" << us << "}";
        return ok(data.str());
    }
    if (path.rfind("/verify-du", 0) == 0 && method == "GET") {
        std::string do_id = getQuery(path, "do_id");
        std::string du_id = getQuery(path, "du_id");
        if (do_id.empty() || du_id.empty()) return err("missing do_id or du_id");
        long us=0; bool okv = m_service->verifyDu(do_id, du_id, us);
        std::ostringstream data; data << "{\"ok\":" << (okv?"true":"false") << ",\"verify_us\":" << us << "}";
        return ok(data.str());
    }
    if (path == "/statistics" && method == "GET") {
        auto s = m_service->getStatistics();
        std::ostringstream data; data << "{";
        bool first=true; for (const auto& kv: s){ if(!first) data<<","; first=false; data << "\"" << kv.first << "\":\"" << kv.second << "\""; }
        data << "}";
        return ok(data.str());
    }
    if (path == "/root-do-set" && method == "GET") {
        std::ostringstream data; data << "{\"root\":\"" << m_service->getDoSetRoot() << "\"}";
        return ok(data.str());
    }
    if (path.rfind("/bench-auth", 0) == 0 && (method == "GET" || method == "POST")) {
        // counts 可选，默认 20,40,60,80,100
        std::vector<int> counts = {20,40,60,80,100};
        {
            size_t q = path.find('?');
            if (q != std::string::npos) {
                std::string c = getQuery(path, "counts");
                if (!c.empty()) {
                    counts.clear();
                    std::istringstream ss(c); std::string item;
                    while (std::getline(ss, item, ',')) {
                        try { int v = std::stoi(item); if (v>0) counts.push_back(v); } catch(...) {}
                    }
                    if (counts.empty()) counts = {20,40,60,80,100};
                }
            }
            if (method == "POST" && !body.empty()) {
                // 支持表单：counts=10,50,100 或简单 JSON {"counts":"10,50,100"}
                size_t p = body.find("counts=");
                if (p != std::string::npos) {
                    std::string c = body.substr(p+7);
                    size_t amp = c.find('&'); if (amp!=std::string::npos) c = c.substr(0, amp);
                    if (!c.empty()) {
                        counts.clear();
                        std::istringstream ss(c); std::string item;
                        while (std::getline(ss, item, ',')) {
                            try { int v = std::stoi(item); if (v>0) counts.push_back(v); } catch(...) {}
                        }
                        if (counts.empty()) counts = {20,40,60,80,100};
                    }
                } else {
                    size_t k = body.find("\"counts\"");
                    if (k != std::string::npos) {
                        size_t q1 = body.find('"', body.find(':', k)+1);
                        size_t q2 = (q1==std::string::npos) ? std::string::npos : body.find('"', q1+1);
                        if (q1!=std::string::npos && q2!=std::string::npos && q2>q1+1) {
                            std::string c = body.substr(q1+1, q2-q1-1);
                            counts.clear();
                            std::istringstream ss(c); std::string item;
                            while (std::getline(ss, item, ',')) {
                                try { int v = std::stoi(item); if (v>0) counts.push_back(v); } catch(...) {}
                            }
                            if (counts.empty()) counts = {20,40,60,80,100};
                        }
                    }
                }
            }
        }
        std::ostringstream arr; arr << "[";
        bool first=true;
        for (int n : counts) {
            // 生成 n 个用户（DU）
            std::vector<std::string> dus; dus.reserve(n);
            for (int i=1;i<=n;i++){ char buf[32]; std::snprintf(buf,sizeof(buf),"u%05d", i); dus.emplace_back(buf); }
            const std::string do_id = "bench_do";
            long build_us=0; std::string do_root, set_root;
            if (!m_service->registerDoWithDus(do_id, dus, build_us, do_root, set_root)) return err("register failed in bench");
            // 在 Enclave 内循环执行验证，App 侧一次 ECALL 计时，降低 ECALL 固定开销影响
            const int rounds = std::max(20000, n * 200); // 随 n 增加 rounds，让复杂度差异更明显
            long total_us = 0;
            bool ok_bench = m_service->benchVerify(do_id, rounds, total_us);
            double avg_us = ok_bench && rounds>0 ? (double)total_us / (double)rounds : 0.0;
            long bytes=0; (void)m_service->getDuTreeStorageBytes(do_id, bytes);
            double mb = bytes / (1024.0*1024.0);
            if (!first) arr << ","; first=false;
            arr << "{\"n\":"<<n<<",\"ok\":"<<(ok_bench?"true":"false")<<",\"verify_us\":"<<std::fixed<<std::setprecision(3)<<avg_us<<",\"storage_mb\":"<<std::fixed<<std::setprecision(6)<<mb<<",\"storage_bytes\":"<<bytes<<"}";
        }
        arr << "]";
        return ok(arr.str());
    }
    return err("not found");
}



