#include "kit/Words.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace uc {

std::string plainNumber(double value) {
    if (!(value > 0.0) || value > 1e15) return "0";
    const int size = static_cast<int>(std::floor(std::log10(value)));  // 2 for 270: one less than its digits
    const double unit = std::pow(10.0, size - 1);
    const double rounded = std::round(value / unit) * unit;
    char text[64];
    snprintf(text, sizeof(text), "%.*f", std::max(0, 1 - size), rounded);
    std::string out = text;
    const size_t point = out.find('.');
    for (size_t at = (point == std::string::npos ? out.size() : point); at > 3; at -= 3) out.insert(at - 3, ",");
    return out;
}

}  // namespace uc
