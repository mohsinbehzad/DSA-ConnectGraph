#pragma once
// Just enough JSON output for the web server. Every function returns finished JSON text.
#include <cmath>
#include <cstdio>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace json {

inline std::string str(const std::string& s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += (char)c;
        } else if (c < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof buf, "\\u%04x", c);
            out += buf;
        } else {
            out += (char)c;
        }
    }
    return out + "\"";
}
inline std::string boolean(bool b) { return b ? "true" : "false"; }
template <typename T>
std::string num(T v) {
    static_assert(std::is_arithmetic<T>::value, "num() needs a number");
    if (!std::isfinite((double)v)) return "null";
    if (std::is_integral<T>::value) return std::to_string(v);
    char buf[48];
    std::snprintf(buf, sizeof buf, "%.3f", (double)v);
    return buf;
}
inline std::string arr(const std::vector<std::string>& items) {
    std::string out = "[";
    for (size_t i = 0; i < items.size(); ++i) out += (i ? "," : "") + items[i];
    return out + "]";
}
// Values must already be JSON text.
inline std::string obj(const std::vector<std::pair<std::string, std::string>>& fields) {
    std::string out = "{";
    for (size_t i = 0; i < fields.size(); ++i) out += (i ? "," : "") + str(fields[i].first) + ":" + fields[i].second;
    return out + "}";
}

}  // namespace json
