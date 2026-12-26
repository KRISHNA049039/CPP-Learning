#include "dataframe.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <numeric>
#include <sstream>
#include <stdexcept>

namespace mp {

namespace {

std::string trim(const std::string& s) {
    auto start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    auto end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

std::vector<std::string> split_csv_line(const std::string& line) {
    std::vector<std::string> cells;
    std::string cell;
    bool in_quotes = false;
    for (char ch : line) {
        if (ch == '"') {
            in_quotes = !in_quotes;
        } else if (ch == ',' && !in_quotes) {
            cells.push_back(trim(cell));
            cell.clear();
        } else {
            cell.push_back(ch);
        }
    }
    cells.push_back(trim(cell));
    return cells;
}

bool try_parse_i64(const std::string& s, std::int64_t& out) {
    if (s.empty()) return false;
    try {
        std::size_t idx = 0;
        long long v = std::stoll(s, &idx);
        if (idx != s.size()) return false;
        out = static_cast<std::int64_t>(v);
        return true;
    } catch (...) {
        return false;
    }
}

bool try_parse_double(const std::string& s, double& out) {
    if (s.empty()) return false;
    try {
        std::size_t idx = 0;
        double v = std::stod(s, &idx);
        if (idx != s.size()) return false;
        out = v;
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace

std::string Column::format_cell(std::size_t row) const {
    if (is_null(row)) return "NaN";
    std::ostringstream oss;
    switch (type) {
    case ColumnType::Int64:
        return std::to_string(i64[row]);
    case ColumnType::Double:
        oss << std::fixed << std::setprecision(2) << f64[row];
        return oss.str();
    case ColumnType::String:
        return str[row];
    }
    return "";
}

double Column::as_double(std::size_t row) const {
    if (type == ColumnType::Double) return f64[row];
    if (type == ColumnType::Int64) return static_cast<double>(i64[row]);
    throw std::runtime_error("Column '" + name + "' is not numeric");
}

DataFrame DataFrame::from_csv_string(const std::string& csv_text) {
    std::istringstream iss(csv_text);
    std::string line;
    if (!std::getline(iss, line)) return DataFrame{};
    auto headers = split_csv_line(line);

    std::vector<std::vector<std::string>> raw_cols(headers.size());
    while (std::getline(iss, line)) {
        if (trim(line).empty()) continue;
        auto cells = split_csv_line(line);
        for (std::size_t c = 0; c < headers.size(); ++c) {
            raw_cols[c].push_back(c < cells.size() ? cells[c] : "");
        }
    }

    DataFrame df;
    for (std::size_t c = 0; c < headers.size(); ++c) {
        const auto& vals = raw_cols[c];
        bool all_i64 = true;
        bool all_f64 = true;
        bool saw_value = false;
        for (const auto& v : vals) {
            if (v.empty() || v == "NaN" || v == "null") continue;
            saw_value = true;
            std::int64_t tmp_i = 0;
            double tmp_d = 0.0;
            if (!try_parse_i64(v, tmp_i)) all_i64 = false;
            if (!try_parse_double(v, tmp_d)) all_f64 = false;
        }

        Column col;
        col.name = headers[c];
        col.valid.reserve(vals.size());

        if (saw_value && all_i64) {
            col.type = ColumnType::Int64;
            col.i64.reserve(vals.size());
            for (const auto& v : vals) {
                std::int64_t x = 0;
                if (try_parse_i64(v, x)) {
                    col.i64.push_back(x);
                    col.valid.push_back(1);
                } else {
                    col.i64.push_back(0);
                    col.valid.push_back(0);
                }
            }
        } else if (saw_value && all_f64) {
            col.type = ColumnType::Double;
            col.f64.reserve(vals.size());
            for (const auto& v : vals) {
                double x = 0.0;
                if (try_parse_double(v, x)) {
                    col.f64.push_back(x);
                    col.valid.push_back(1);
                } else {
                    col.f64.push_back(0.0);
                    col.valid.push_back(0);
                }
            }
        } else {
            col.type = ColumnType::String;
            col.str.reserve(vals.size());
            for (const auto& v : vals) {
                if (v.empty() || v == "NaN" || v == "null") {
                    col.str.emplace_back("");
                    col.valid.push_back(0);
                } else {
                    col.str.push_back(v);
                    col.valid.push_back(1);
                }
            }
        }
        df.cols_.push_back(std::move(col));
    }
    return df;
}

DataFrame DataFrame::read_csv(const std::string& path) {
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("Failed to open CSV file: " + path);
    }
    std::ostringstream oss;
    oss << file.rdbuf();
    return from_csv_string(oss.str());
}

std::size_t DataFrame::nrows() const {
    return cols_.empty() ? 0 : cols_[0].size();
}

std::size_t DataFrame::ncols() const {
    return cols_.size();
}

int DataFrame::find_column(const std::string& name) const {
    for (std::size_t i = 0; i < cols_.size(); ++i) {
        if (cols_[i].name == name) return static_cast<int>(i);
    }
    return -1;
}

const Column& DataFrame::column(const std::string& name) const {
    int idx = find_column(name);
    if (idx < 0) throw std::runtime_error("Unknown column: " + name);
    return cols_[static_cast<std::size_t>(idx)];
}

void DataFrame::add_column(Column col) {
    if (!cols_.empty() && col.size() != nrows()) {
        throw std::runtime_error("Column length mismatch");
    }
    cols_.push_back(std::move(col));
}

void DataFrame::head(std::size_t n) const {
    std::size_t rows_to_show = std::min(n, nrows());
    std::vector<std::size_t> widths(cols_.size(), 0);
    for (std::size_t c = 0; c < cols_.size(); ++c) {
        widths[c] = cols_[c].name.size();
        for (std::size_t r = 0; r < rows_to_show; ++r) {
            widths[c] = std::max(widths[c], cols_[c].format_cell(r).size());
        }
    }

    auto print_sep = [&]() {
        std::cout << "+";
        for (std::size_t w : widths) std::cout << std::string(w + 2, '-') << "+";
        std::cout << "\n";
    };

    print_sep();
    std::cout << "|";
    for (std::size_t c = 0; c < cols_.size(); ++c) {
        std::cout << " " << std::setw(static_cast<int>(widths[c])) << std::left
                  << cols_[c].name << " |";
    }
    std::cout << "\n";
    print_sep();
    for (std::size_t r = 0; r < rows_to_show; ++r) {
        std::cout << "|";
        for (std::size_t c = 0; c < cols_.size(); ++c) {
            std::cout << " " << std::setw(static_cast<int>(widths[c])) << std::left
                      << cols_[c].format_cell(r) << " |";
        }
        std::cout << "\n";
    }
    print_sep();
    std::cout << "[" << nrows() << " rows x " << ncols() << " cols]\n";
}

void DataFrame::describe() const {
    std::cout << std::left << std::setw(14) << "column"
              << std::setw(8) << "count"
              << std::setw(8) << "nulls"
              << std::setw(12) << "mean"
              << std::setw(12) << "std"
              << std::setw(12) << "min"
              << std::setw(12) << "max" << "\n";
    std::cout << std::string(78, '-') << "\n";

    for (const auto& col : cols_) {
        if (col.type == ColumnType::String) continue;
        std::size_t count = 0;
        std::size_t nulls = 0;
        double sum = 0.0;
        double mn = std::numeric_limits<double>::infinity();
        double mx = -std::numeric_limits<double>::infinity();

        for (std::size_t r = 0; r < col.size(); ++r) {
            if (col.is_null(r)) {
                ++nulls;
                continue;
            }
            double v = col.as_double(r);
            ++count;
            sum += v;
            mn = std::min(mn, v);
            mx = std::max(mx, v);
        }
        double mean = count ? (sum / static_cast<double>(count)) : 0.0;
        double sq = 0.0;
        for (std::size_t r = 0; r < col.size(); ++r) {
            if (col.is_null(r)) continue;
            double d = col.as_double(r) - mean;
            sq += d * d;
        }
        double stddev = (count > 1) ? std::sqrt(sq / static_cast<double>(count - 1)) : 0.0;

        std::cout << std::left << std::setw(14) << col.name
                  << std::setw(8) << count
                  << std::setw(8) << nulls
                  << std::fixed << std::setprecision(2)
                  << std::setw(12) << mean
                  << std::setw(12) << stddev
                  << std::setw(12) << (count ? mn : 0.0)
                  << std::setw(12) << (count ? mx : 0.0) << "\n";
    }
}

DataFrame DataFrame::take_rows(const std::vector<std::size_t>& indices) const {
    DataFrame out;
    out.cols_.reserve(cols_.size());
    for (const auto& src : cols_) {
        Column dst;
        dst.name = src.name;
        dst.type = src.type;
        dst.valid.reserve(indices.size());
        if (src.type == ColumnType::Int64) dst.i64.reserve(indices.size());
        if (src.type == ColumnType::Double) dst.f64.reserve(indices.size());
        if (src.type == ColumnType::String) dst.str.reserve(indices.size());

        for (std::size_t r : indices) {
            dst.valid.push_back(src.valid[r]);
            if (src.type == ColumnType::Int64) dst.i64.push_back(src.i64[r]);
            if (src.type == ColumnType::Double) dst.f64.push_back(src.f64[r]);
            if (src.type == ColumnType::String) dst.str.push_back(src.str[r]);
        }
        out.cols_.push_back(std::move(dst));
    }
    return out;
}

DataFrame DataFrame::select(const std::vector<std::string>& col_names) const {
    DataFrame out;
    for (const auto& name : col_names) {
        out.cols_.push_back(column(name));
    }
    return out;
}

DataFrame DataFrame::filter(const std::function<bool(const DataFrame&, std::size_t)>& pred) const {
    std::vector<std::size_t> keep;
    for (std::size_t r = 0; r < nrows(); ++r) {
        if (pred(*this, r)) keep.push_back(r);
    }
    return take_rows(keep);
}

DataFrame DataFrame::sort_by(const std::string& col_name, bool ascending) const {
    const Column& key = column(col_name);
    std::vector<std::size_t> idx(nrows());
    std::iota(idx.begin(), idx.end(), 0);

    std::stable_sort(idx.begin(), idx.end(), [&](std::size_t a, std::size_t b) {
        if (key.is_null(a) != key.is_null(b)) return !key.is_null(a);
        if (key.is_null(a)) return false;
        int cmp = 0;
        if (key.type == ColumnType::Int64) {
            cmp = (key.i64[a] < key.i64[b]) ? -1 : (key.i64[a] > key.i64[b] ? 1 : 0);
        } else if (key.type == ColumnType::Double) {
            cmp = (key.f64[a] < key.f64[b]) ? -1 : (key.f64[a] > key.f64[b] ? 1 : 0);
        } else {
            cmp = (key.str[a] < key.str[b]) ? -1 : (key.str[a] > key.str[b] ? 1 : 0);
        }
        return ascending ? (cmp < 0) : (cmp > 0);
    });
    return take_rows(idx);
}

DataFrame DataFrame::with_computed_double(
    const std::string& new_col,
    const std::function<double(const DataFrame&, std::size_t)>& fn) const {
    DataFrame out = *this;
    Column col;
    col.name = new_col;
    col.type = ColumnType::Double;
    col.f64.reserve(nrows());
    col.valid.reserve(nrows());
    for (std::size_t r = 0; r < nrows(); ++r) {
        double v = fn(*this, r);
        if (std::isnan(v)) {
            col.f64.push_back(0.0);
            col.valid.push_back(0);
        } else {
            col.f64.push_back(v);
            col.valid.push_back(1);
        }
    }
    out.add_column(std::move(col));
    return out;
}

DataFrame DataFrame::group_by_agg(const std::string& key_col,
                                  const std::string& value_col,
                                  AggFunc func) const {
    const Column& k = column(key_col);
    const Column& v = column(value_col);

    struct Acc {
        std::size_t count = 0;
        double sum = 0.0;
        double mn = std::numeric_limits<double>::infinity();
        double mx = -std::numeric_limits<double>::infinity();
    };
    std::map<std::string, Acc> groups;

    for (std::size_t r = 0; r < nrows(); ++r) {
        if (k.is_null(r) || v.is_null(r)) continue;
        std::string key_str = k.format_cell(r);
        double val = v.as_double(r);
        auto& a = groups[key_str];
        ++a.count;
        a.sum += val;
        a.mn = std::min(a.mn, val);
        a.mx = std::max(a.mx, val);
    }

    const char* suffix = "_sum";
    if (func == AggFunc::Count) suffix = "_count";
    if (func == AggFunc::Mean) suffix = "_mean";
    if (func == AggFunc::Min) suffix = "_min";
    if (func == AggFunc::Max) suffix = "_max";

    Column out_key;
    out_key.name = key_col;
    out_key.type = ColumnType::String;

    Column out_val;
    out_val.name = value_col + suffix;
    out_val.type = ColumnType::Double;

    for (const auto& [name, a] : groups) {
        out_key.str.push_back(name);
        out_key.valid.push_back(1);
        double result = 0.0;
        switch (func) {
        case AggFunc::Count: result = static_cast<double>(a.count); break;
        case AggFunc::Sum: result = a.sum; break;
        case AggFunc::Mean: result = a.count ? a.sum / static_cast<double>(a.count) : 0.0; break;
        case AggFunc::Min: result = a.mn; break;
        case AggFunc::Max: result = a.mx; break;
        }
        out_val.f64.push_back(result);
        out_val.valid.push_back(1);
    }

    DataFrame out;
    out.add_column(std::move(out_key));
    out.add_column(std::move(out_val));
    return out;
}

} // namespace mp
