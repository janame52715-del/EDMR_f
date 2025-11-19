#include "CSVLoader.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <stdexcept>
#include <cmath>

std::vector<std::string> CSVLoader::split(const std::string& s, char delimiter) {
    std::vector<std::string> tokens;
    std::string token;
    std::istringstream tokenStream(s);
    while (std::getline(tokenStream, token, delimiter)) {
        tokens.push_back(token);
    }
    return tokens;
}

std::map<std::string, int> CSVLoader::getHeaderMap(const std::string& header_line) {
    std::map<std::string, int> header_map;
    std::vector<std::string> headers = split(header_line, ',');
    for (size_t i = 0; i < headers.size(); ++i) {
        header_map[headers[i]] = i;
    }
    return header_map;
}

std::vector<std::vector<double>> CSVLoader::parseContent(const std::string& content, bool has_header) {
    std::vector<std::vector<double>> data;
    std::istringstream iss(content);
    std::string line;

    if (has_header) {
        std::getline(iss, line);
    }

    while (std::getline(iss, line)) {
        if (line.empty()) continue;
        std::vector<std::string> string_values = split(line, ',');
        std::vector<double> row;
        for (const std::string& s_val : string_values) {
            try {
                row.push_back(std::stod(s_val));
            } catch (const std::invalid_argument&) {
                row.push_back(0.0);
            } catch (const std::out_of_range&) {
                row.push_back(0.0);
            }
        }
        if (!row.empty()) {
            data.push_back(row);
        }
    }
    return data;
}

std::vector<std::vector<double>> CSVLoader::loadAndParse(const std::string& file_path, bool has_header) {
    std::ifstream file(file_path);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open CSV file: " + file_path);
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    return parseContent(buffer.str(), has_header);
}

// 内部：尝试将字符串解析为 double，失败返回 pair(false,0)
static std::pair<bool,double> tryParseDouble(const std::string& s) {
    try {
        size_t idx=0;
        double v = std::stod(s, &idx);
        if (idx == s.size()) return {true, v};
        return {false, 0.0};
    } catch (...) {
        return {false, 0.0};
    }
}

// 内部：把 age 区间如 "[40-50)" 映射为中点 45
static bool parseAgeBracket(const std::string& s, double& out) {
    if (s.size() >= 5 && s.front() == '[' && s.find('-') != std::string::npos) {
        size_t dash = s.find('-');
        size_t endp = s.find(')');
        if (endp == std::string::npos) endp = s.size();
        std::string a = s.substr(1, dash-1);
        std::string b = s.substr(dash+1, endp - (dash+1));
        auto pa = tryParseDouble(a);
        auto pb = tryParseDouble(b);
        if (pa.first && pb.first) { out = (pa.second + pb.second) / 2.0; return true; }
    }
    return false;
}

CSVLoader::PreprocessResult CSVLoader::preprocessCSV(const std::string& file_path, const PreprocessOptions& opts) {
    std::ifstream file(file_path);
    if (!file.is_open()) throw std::runtime_error("Failed to open CSV file: " + file_path);
    std::string line;
    if (!std::getline(file, line)) throw std::runtime_error("Empty CSV: " + file_path);
    std::vector<std::string> headers = split(line, ',');
    std::map<std::string,int> idx;
    for (size_t i=0;i<headers.size();++i) idx[headers[i]] = (int)i;

    // 决定选取列
    std::vector<std::string> cols = opts.selectColumns;
    if (cols.empty()) cols = headers; // 默认全选

    // 目标列索引（若找不到则视为无目标列，不抛异常）
    int tgtIdx = -1;
    bool targetExists = false;
    if (!opts.targetColumn.empty()) {
        auto it = idx.find(opts.targetColumn);
        if (it != idx.end()) { tgtIdx = it->second; targetExists = true; }
    }

    // 为每个选择列准备 label 编码映射（只在非数值时使用）
    std::map<std::string, std::map<std::string,int>> labelMaps;
    std::vector<std::string> featureNames;

    // 先读取数据，构建 label 字典
    std::vector<std::vector<std::string>> rawRows;
    while (std::getline(file, line)) {
        if (line.empty()) continue;
        rawRows.push_back(split(line, ','));
    }

    // 构建 label 字典
    for (const auto& colName : cols) {
        if (colName == opts.targetColumn) continue;
        auto itc = idx.find(colName);
        if (itc == idx.end()) continue;
        int c = itc->second;
        bool seenNonNumeric = false;
        for (const auto& r : rawRows) {
            if (c >= (int)r.size()) continue;
            const std::string& sv = r[c];
            double dv=0.0;
            if (parseAgeBracket(sv, dv)) continue;
            auto pr = tryParseDouble(sv);
            if (!pr.first) { seenNonNumeric = true; break; }
        }
        if (seenNonNumeric) {
            std::map<std::string,int> mp;
            int nextId = 0;
            for (const auto& r : rawRows) {
                if (c >= (int)r.size()) continue;
                const std::string& sv = r[c];
                if (!mp.count(sv)) mp[sv] = nextId++;
            }
            labelMaps[colName] = mp;
        }
    }

    // 构建数值矩阵
    PreprocessResult out;
    for (const auto& colName : cols) {
        featureNames.push_back(colName);
    }
    if (targetExists) {
        // 确保 target 在最后
        std::vector<std::string> newFeat;
        for (const auto& f : featureNames) if (f != opts.targetColumn) newFeat.push_back(f);
        newFeat.push_back(opts.targetColumn);
        featureNames.swap(newFeat);
    }

    out.featureNames = featureNames;
    out.targetIndex = -1;
    if (targetExists) {
        for (size_t i=0;i<out.featureNames.size();++i) if (out.featureNames[i]==opts.targetColumn) out.targetIndex = (int)i;
    }

    for (const auto& r : rawRows) {
        std::vector<double> rowVals;
        rowVals.reserve(featureNames.size());
        for (const auto& fname : featureNames) {
            auto itc = idx.find(fname);
            int c = (itc==idx.end() ? -1 : itc->second);
            std::string sv = (c>=0 && c<(int)r.size()) ? r[c] : "";
            double dv = 0.0;
            if (fname == "age") {
                if (!parseAgeBracket(sv, dv)) { auto pr = tryParseDouble(sv); dv = pr.first ? pr.second : 0.0; }
            } else if (labelMaps.count(fname)) {
                // label encoding（包含 readmitted 等）
                auto& mp = labelMaps[fname];
                auto itv = mp.find(sv);
                if (itv == mp.end()) { int nid=(int)mp.size(); mp[sv]=nid; dv = nid; }
                else dv = itv->second;
            } else {
                auto pr = tryParseDouble(sv);
                dv = pr.first ? pr.second : 0.0;
            }
            rowVals.push_back(dv);
        }
        out.rows.push_back(std::move(rowVals));
    }

    // 标准化（除目标列外）
    if (opts.standardize && !out.rows.empty()) {
        size_t colsN = out.rows[0].size();
        std::vector<double> mean(colsN, 0.0), stddev(colsN, 0.0);
        for (const auto& rr : out.rows) for (size_t j=0;j<colsN;j++) mean[j] += rr[j];
        for (size_t j=0;j<colsN;j++) mean[j] /= (double)out.rows.size();
        for (const auto& rr : out.rows) for (size_t j=0;j<colsN;j++){ double d=rr[j]-mean[j]; stddev[j]+=d*d; }
        for (size_t j=0;j<colsN;j++) stddev[j] = std::sqrt(stddev[j] / std::max<size_t>(1, out.rows.size()-1));
        for (auto& rr : out.rows) {
            for (size_t j=0;j<colsN;j++) {
                if ((int)j == out.targetIndex) continue;
                if (stddev[j] > 1e-12) rr[j] = (rr[j] - mean[j]) / stddev[j];
            }
        }
    }
    return out;
}

CSVLoader::PreprocessResult CSVLoader::preprocessDiabeticDefault(const std::string& file_path) {
    PreprocessOptions opts;
    // 仅读取 num_medications 一列；不设置目标列；不做标准化
    opts.selectColumns = { "num_medications" };
    opts.targetColumn = "";
    opts.standardize = false;

    // 先预处理
    auto res = preprocessCSV(file_path, opts);

    // 将 readmitted 进一步二值化：NO=0，其它(>30,<30)统一为 1
    int ti = res.targetIndex;
    if (ti >= 0) {
        for (auto& r : res.rows) {
            double y = r[(size_t)ti];
            // 由于 readmitted 经 label 编码为 0..K，我们再把“非 NO”的类别都映射为 1
            // 简单策略：只要不等于编码 0，则记为 1
            r[(size_t)ti] = (y == 0.0 ? 0.0 : 1.0);
        }
    }
    return res;
}
