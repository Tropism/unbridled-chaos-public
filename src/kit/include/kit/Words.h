// Numbers put into words for the panels.
#pragma once
#include <string>

namespace uc {

// A number to two figures, written out in full with its thousands marked off: 0.000038, 4.7, 270,000.
// Nothing, or less, or more than a thousand million million: "0".
std::string plainNumber(double value);

}  // namespace uc
