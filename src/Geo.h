#pragma once
// City coordinates + haversine distance (used for distance-aware paths).
#include <cmath>
#include <string>
#include <vector>
#include "Text.h"

namespace geo {

struct City {
    const char* name;
    double lat, lon;
};

inline const std::vector<City>& cities() {
    static const std::vector<City> v = {
        {"Islamabad", 33.6844, 73.0479},  {"Rawalpindi", 33.5651, 73.0169}, {"Lahore", 31.5204, 74.3587},
        {"Karachi", 24.8607, 67.0011},    {"Peshawar", 34.0151, 71.5249},   {"Quetta", 30.1798, 66.9750},
        {"Multan", 30.1575, 71.5249},     {"Faisalabad", 31.4504, 73.1350}, {"Sialkot", 32.4945, 74.5229},
        {"Gujranwala", 32.1877, 74.1945}, {"Hyderabad", 25.3960, 68.3578},  {"Abbottabad", 34.1688, 73.2215},
        {"Sargodha", 32.0740, 72.6861},   {"Bahawalpur", 29.3544, 71.6911}, {"Mardan", 34.1989, 72.0231}};
    return v;
}

inline const City* find(const std::string& name) {
    std::string key = toLower(trim(name));
    for (const City& c : cities())
        if (toLower(c.name) == key) return &c;
    return nullptr;
}

// Proper-cased city name, or "" when the city is not in the table.
inline std::string canonical(const std::string& name) {
    const City* c = find(name);
    return c ? c->name : "";
}

inline double haversineKm(double lat1, double lon1, double lat2, double lon2) {
    const double R = 6372.8;
    double dLat = (lat2 - lat1) * M_PI / 180.0, dLon = (lon2 - lon1) * M_PI / 180.0;
    lat1 *= M_PI / 180.0;
    lat2 *= M_PI / 180.0;
    double a = std::pow(std::sin(dLat / 2), 2) + std::pow(std::sin(dLon / 2), 2) * std::cos(lat1) * std::cos(lat2);
    return R * 2 * std::asin(std::sqrt(a));
}

// 0 when the cities are equal or unknown.
inline double distanceKm(const std::string& a, const std::string& b) {
    const City* x = find(a);
    const City* y = find(b);
    if (!x || !y || x == y) return 0.0;
    return haversineKm(x->lat, x->lon, y->lat, y->lon);
}

}  // namespace geo
