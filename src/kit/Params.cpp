#include "kit/Params.h"

#include <cmath>

namespace uc {

double clamped(const ParamSpec& spec, double value) {
    if (spec.kind == ParamSpec::Kind::Toggle) return value >= 0.5 ? 1.0 : 0.0;  // not-a-number is "off"
    if (spec.kind == ParamSpec::Kind::Choice) {
        const double last = spec.choices.empty() ? 0.0 : static_cast<double>(spec.choices.size() - 1);
        if (!(value == value)) value = spec.start;
        value = std::round(value);
        return value < 0.0 ? 0.0 : value > last ? last : value;
    }
    if (spec.kind == ParamSpec::Kind::Button) return 0.0;             // a button has no value
    if (!(value == value)) return spec.automatic ? 0.0 : spec.start;  // not a number
    if (spec.automatic && value <= 0.0) return 0.0;
    if (spec.kind == ParamSpec::Kind::Whole) value = std::round(value);
    if (value < spec.lowest) return spec.lowest;
    if (value > spec.highest) return spec.highest;
    return value;
}

}  // namespace uc
