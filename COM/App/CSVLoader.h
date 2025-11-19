#ifndef CSV_LOADER_H
#define CSV_LOADER_H

#include <string>
#include <vector>
#include <map>

class CSVLoader {
public:
    static std::vector<std::vector<double>> loadAndParse(const std::string& file_path, bool has_header = true);
    static std::vector<std::vector<double>> parseContent(const std::string& content, bool has_header = true);
    static std::map<std::string, int> getHeaderMap(const std::string& header_line);
    static std::vector<std::string> split(const std::string& s, char delimiter);

    // 预处理配置
    struct PreprocessOptions {
        // 要选择的列名（按 CSV 表头）；为空则使用默认策略（diabetic.csv 使用默认列）
        std::vector<std::string> selectColumns;
        // 目标列（回归/分类的标签列）；若非空，将在数值矩阵的最后一列作为 y
        std::string targetColumn;
        // 对选择的（非目标）列做标准化（z-score）
        bool standardize = true;
    };

    // 预处理结果
    struct PreprocessResult {
        std::vector<std::vector<double>> rows;    // 数值矩阵；若指定 targetColumn，则其值在每行最后
        std::vector<std::string> featureNames;    // 与 rows 每列对应的特征名（含 target 时，将 target 放在最后）
        int targetIndex = -1;                     // 目标列索引（在 rows 中），未指定则为 -1
    };

    // 通用 CSV 预处理：选择列、简单编码（数值直读，类别做 label encoding），可选标准化
    static PreprocessResult preprocessCSV(const std::string& file_path, const PreprocessOptions& opts);

    // diabetic.csv 默认特征工程（数值列直接使用；类别列采用 label encoding，age 使用区间中点；readmitted 映射为二分类 0/1）
    static PreprocessResult preprocessDiabeticDefault(const std::string& file_path);
};

#endif // CSV_LOADER_H

