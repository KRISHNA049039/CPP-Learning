#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace mp {

enum class ColumnType { Int64, Double, String };

enum class AggFunc { Count, Sum, Mean, Min, Max };

// Columnar storage (like pandas / Apache Arrow / Polars):
// Contiguous typed vectors give vastly better CPU cache locality than row-by-row structs.
struct Column {
    std::string name;
    ColumnType type = ColumnType::String;
    std::vector<std::int64_t> i64;
    std::vector<double> f64;
    std::vector<std::string> str;
    std::vector<std::uint8_t> valid; // 1 = present, 0 = null/missing

    std::size_t size() const { return valid.size(); }
    bool is_null(std::size_t row) const { return valid[row] == 0; }
    std::string format_cell(std::size_t row) const;
    double as_double(std::size_t row) const;
};

class DataFrame {
public:
    static DataFrame from_csv_string(const std::string& csv_text);
    static DataFrame read_csv(const std::string& path);

    std::size_t nrows() const;
    std::size_t ncols() const;
    const std::vector<Column>& columns() const { return cols_; }
    const Column& column(const std::string& name) const;
    int find_column(const std::string& name) const;

    void add_column(Column col);
    void head(std::size_t n = 10) const;
    void describe() const;

    DataFrame select(const std::vector<std::string>& col_names) const;
    DataFrame filter(const std::function<bool(const DataFrame&, std::size_t)>& pred) const;
    DataFrame sort_by(const std::string& col_name, bool ascending = true) const;
    DataFrame with_computed_double(
        const std::string& new_col,
        const std::function<double(const DataFrame&, std::size_t)>& fn) const;
    DataFrame group_by_agg(const std::string& key_col,
                           const std::string& value_col,
                           AggFunc func) const;

private:
    std::vector<Column> cols_;
    DataFrame take_rows(const std::vector<std::size_t>& indices) const;
};

} // namespace mp
