#include "dataframe.hpp"

#include <iostream>
#include <limits>

int main() {
    std::cout << "=== 04: Mini-Pandas Columnar DataFrame (Static Library: libminipandas.a) ===\n\n";

    const std::string csv = R"(dept,employee,salary,bonus_pct,years
Engineering,Alice,145000,12.5,5
Engineering,Bob,128000,10.0,3
Engineering,Charlie,160000,15.0,8
Sales,Diana,95000,20.0,4
Sales,Evan,88000,,2
Sales,Fiona,112000,18.5,6
Design,Grace,118000,9.0,4
Design,Henry,105000,8.0,2
)";

    auto df = mp::DataFrame::from_csv_string(csv);

    std::cout << "[1] Raw Table (notice Evan's missing bonus_pct tracked in null bitmap!)\n";
    df.head();

    std::cout << "\n[2] describe() — Summary Statistics on Numeric Columns\n";
    df.describe();

    std::cout << "\n[3] Computed Column + Filter + Select + Sort (chaining like pandas!)\n";
    const auto& sal = df.column("salary");
    const auto& bonus = df.column("bonus_pct");
    auto enriched = df.with_computed_double("total_comp", [&](const mp::DataFrame&, std::size_t r) {
        if (sal.is_null(r) || bonus.is_null(r)) return std::numeric_limits<double>::quiet_NaN();
        return sal.as_double(r) * (1.0 + bonus.as_double(r) / 100.0);
    });

    auto top_earners = enriched
        .filter([](const mp::DataFrame& d, std::size_t r) {
            return !d.column("total_comp").is_null(r) && d.column("salary").as_double(r) >= 100000.0;
        })
        .select({"employee", "dept", "total_comp"})
        .sort_by("total_comp", false);
    top_earners.head();

    std::cout << "\n[4] group_by(\"dept\").agg(\"salary\", Mean)\n";
    auto by_dept = df.group_by_agg("dept", "salary", mp::AggFunc::Mean)
                     .sort_by("salary_mean", false);
    by_dept.head();

    std::cout << "\nTip: this executable linked against static archive build/libminipandas.a!\n";
    return 0;
}
