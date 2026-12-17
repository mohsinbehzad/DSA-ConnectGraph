#pragma once
// Small string helpers + timer used everywhere.
#include <algorithm>
#include <cctype>
#include <chrono>
#include <string>
#include <vector>

inline std::string toLower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

inline std::string trim(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && std::isspace((unsigned char)s[b])) ++b;
    while (e > b && std::isspace((unsigned char)s[e - 1])) --e;
    return s.substr(b, e - b);
}

inline std::vector<std::string> split(const std::string& s, char d, bool skipEmpty = true) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == d) {
            if (!skipEmpty || !cur.empty()) out.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    if (!skipEmpty || !cur.empty()) out.push_back(cur);
    return out;
}

inline std::string join(const std::vector<std::string>& v, const std::string& sep) {
    std::string out;
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) out += sep;
        out += v[i];
    }
    return out;
}

// Removes characters that would break the save-file format.
inline std::string sanitize(std::string s) {
    for (char& c : s)
        if (c == '|' || c == ',' || c == '\n' || c == '\r') c = ' ';
    return trim(s);
}

// For post / comment text: keeps commas, strips what would break the save file, caps the length.
inline std::string sanitizeText(std::string s) {
    for (char& c : s)
        if (c == '|' || c == '\n' || c == '\r') c = (c == '|') ? '/' : ' ';
    s = trim(s);
    if (s.size() > 280) {
        size_t cut = 280;
        while (cut > 0 && ((unsigned char)s[cut] & 0xC0) == 0x80) --cut;  // never cut a UTF-8 character in half
        s.resize(cut);
    }
    return s;
}

inline bool startsWith(const std::string& s, const std::string& p) {
    return s.size() >= p.size() && s.compare(0, p.size(), p) == 0;
}

// Classic Levenshtein distance, DP with two rows. O(|a|*|b|) time, O(|b|) space.
inline int editDistance(const std::string& a, const std::string& b) {
    std::vector<int> prev(b.size() + 1), cur(b.size() + 1);
    for (size_t j = 0; j <= b.size(); ++j) prev[j] = (int)j;
    for (size_t i = 1; i <= a.size(); ++i) {
        cur[0] = (int)i;
        for (size_t j = 1; j <= b.size(); ++j) {
            int cost = a[i - 1] == b[j - 1] ? 0 : 1;
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost});
        }
        std::swap(prev, cur);
    }
    return prev[b.size()];
}

struct Timer {
    std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    double micros() const {
        return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
    }
};
