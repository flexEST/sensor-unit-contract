#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using std::string;
struct Unit { string dimension; long double scale, offset; };
struct Sensor { string unit; long double low, high; };
struct Row { std::size_t line; std::vector<string> fields; };

static std::vector<Row> read(const string& path, const std::vector<string>& header) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot read " + path);
    std::vector<Row> rows;
    string line;
    std::size_t n = 0;
    while (std::getline(in, line)) {
        ++n;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line.find_first_of("\r\0", 0, 2) != string::npos)
            throw std::runtime_error(path + ":" + std::to_string(n) + ": invalid control character");
        std::vector<string> fields;
        std::size_t start = 0;
        for (;;) {
            const auto end = line.find('\t', start);
            fields.push_back(line.substr(start, end == string::npos ? end : end - start));
            if (end == string::npos) break;
            start = end + 1;
        }
        if (rows.empty() && n == 1) {
            if (fields != header) throw std::runtime_error(path + ": bad header");
            rows.push_back({n, {}});
        } else {
            if (fields.size() != header.size() ||
                std::any_of(fields.begin(), fields.end(), [](const string& v){return v.empty();}))
                throw std::runtime_error(path + ":" + std::to_string(n) + ": missing or extra field");
            rows.push_back({n, std::move(fields)});
        }
    }
    if (in.bad()) throw std::runtime_error("read failed: " + path);
    if (rows.empty() || rows.front().line != 1 || !rows.front().fields.empty())
        throw std::runtime_error(path + ": missing header on line 1");
    rows.erase(rows.begin());
    return rows;
}

static long double number(const string& input) {
    // Decimal values only: no hexadecimal, locale punctuation or special floating values.
    if (input.find_first_not_of("0123456789.eE+-") != string::npos)
        throw std::runtime_error("invalid decimal");
    std::size_t end = 0;
    const auto n = std::stold(input, &end);
    if (end != input.size() || !std::isfinite(n)) throw std::runtime_error("invalid decimal");
    return n;
}

template <typename F>
static void checked_rows(const string& path, const std::vector<string>& header, F consume) {
    for (const auto& row : read(path, header)) {
        try { consume(row); }
        catch (const std::exception& e) {
            throw std::runtime_error(path + ":" + std::to_string(row.line) + ": " + e.what());
        }
    }
}

static bool below(long double value, long double bound) {
    const auto tolerance = 16 * std::numeric_limits<long double>::epsilon() *
                           std::max(std::fabs(value), std::fabs(bound));
    return value < bound && bound - value > tolerance;
}

int main(int argc, char** argv) {
    if (argc == 2 && string(argv[1]) == "--help") {
        std::cout << "Usage: sensor-unit-contract UNITS.tsv SENSORS.tsv READINGS.tsv\n";
        return 0;
    }
    if (argc != 4) {
        std::cerr << "Usage: sensor-unit-contract UNITS.tsv SENSORS.tsv READINGS.tsv\n";
        return 2;
    }
    try {
        std::map<string,Unit> units;
        std::map<string,Sensor> sensors;
        checked_rows(argv[1], {"unit","dimension","scale","offset"}, [&](const Row& row){
            const auto& f = row.fields;
            const Unit u{f[1], number(f[2]), number(f[3])};
            if (u.scale <= 0) throw std::runtime_error("unit scale must be positive");
            if (!units.emplace(f[0],u).second) throw std::runtime_error("duplicate unit");
        });
        checked_rows(argv[2], {"sensor","canonical_unit","min","max"}, [&](const Row& row){
            const auto& f = row.fields;
            const Sensor s{f[1], number(f[2]), number(f[3])};
            if (!units.count(s.unit)) throw std::runtime_error("undeclared canonical unit");
            if (s.low > s.high) throw std::runtime_error("minimum exceeds maximum");
            if (!sensors.emplace(f[0],s).second) throw std::runtime_error("duplicate sensor");
        });
        if (units.empty() || sensors.empty()) throw std::runtime_error("unit and sensor contracts must not be empty");
        std::map<string,std::set<string>> used;
        std::size_t rows = 0, accepted = 0, findings = 0;
        std::ostringstream report;
        report << std::setprecision(12) << "status\tline\tsensor\tdetail\n";
        checked_rows(argv[3], {"sensor","unit","value"}, [&](const Row& row){
            const auto& f = row.fields;
            ++rows;
            const auto s = sensors.find(f[0]);
            const auto u = units.find(f[1]);
            auto emit = [&](const string& status, const string& detail) {
                ++findings;
                report << status << '\t' << row.line << '\t' << f[0] << '\t' << detail << '\n';
            };
            if (s == sensors.end()) { emit("UNKNOWN_SENSOR", f[1]); return; }
            if (u == units.end()) { emit("UNKNOWN_UNIT", f[1]); return; }
            const auto& to = units.at(s->second.unit);
            if (u->second.dimension != to.dimension) {
                emit("DIMENSION_MISMATCH", f[1] + " (" + u->second.dimension +
                     ") cannot convert to " + s->second.unit + " (" + to.dimension + ")");
                return;
            }
            long double v;
            try { v = number(f[2]); }
            catch (const std::exception&) { emit("INVALID_VALUE", "expected a finite decimal"); return; }
            const auto converted = f[1] == s->second.unit ? v :
                std::fma(v, u->second.scale, u->second.offset - to.offset) / to.scale;
            if (!std::isfinite(converted)) { emit("CONVERSION_OVERFLOW", f[1]); return; }
            used[f[0]].insert(f[1]);
            if (below(converted, s->second.low) || below(s->second.high, converted)) {
                std::ostringstream detail;
                detail << std::setprecision(12) << converted << ' ' << s->second.unit
                       << " outside [" << s->second.low << ", " << s->second.high << ']';
                emit("OUT_OF_RANGE", detail.str());
            } else {
                ++accepted;
            }
        });
        for (const auto& entry : used) {
            if (entry.second.size() < 2) continue;
            report << "MIXED_UNITS\t-\t" << entry.first << '\t';
            bool first = true;
            for (const auto& unit : entry.second) {
                if (!first) report << ", ";
                report << unit;
                first = false;
            }
            report << '\n';
            ++findings;
        }
        report << "summary\t-\t-\trows=" << rows << " accepted=" << accepted << " findings=" << findings << '\n';
        std::cout << report.str();
        return findings ? 1 : 0;
    } catch (const std::exception& e) {
        std::cerr << "sensor-unit-contract: " << e.what() << '\n';
        return 2;
    }
}
