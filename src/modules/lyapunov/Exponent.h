#pragma once
// The sums behind the Lyapunov fractals, for the processor: the same as field.hlsl's.
//
// The logistic map, next x = r x (1 - x), with one change: r is not one number but two, a and b,
// taken in turn in a fixed order that repeats (the sequence: "AB", "AABAB"...). For each pair
// (a, b) the picture shows the Lyapunov exponent of the run: the average, over many goes, of the
// logarithm of how much one go stretches a small difference in x. Below 0, differences shrink
// and the run settles into a cycle (order); above 0 they grow, and it never settles (chaos).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace uc::modules::lyapunov {

constexpr int kLongest = 16;  // the most letters a sequence can have

// A sequence of the letters A and B: bit i of `pattern` set means the i-th letter is B.
struct Sequence {
    int length = 2;
    uint32_t pattern = 0b10;  // AB

    bool operator==(const Sequence& other) const { return length == other.length && pattern == other.pattern; }
};

inline std::string lettersOf(const Sequence& sequence) {
    std::string letters;
    for (int i = 0; i < sequence.length; ++i) letters += (sequence.pattern >> i) & 1u ? 'B' : 'A';
    return letters;
}

// False if `letters` is not a sequence: empty, too long, or something other than A and B in it.
inline bool sequenceFrom(const std::string& letters, Sequence& sequence) {
    if (letters.empty() || letters.size() > static_cast<size_t>(kLongest)) return false;
    Sequence made;
    made.length = static_cast<int>(letters.size());
    made.pattern = 0;
    for (size_t i = 0; i < letters.size(); ++i) {
        if (letters[i] == 'B')
            made.pattern |= 1u << i;
        else if (letters[i] != 'A')
            return false;
    }
    sequence = made;
    return true;
}

// A sequence fit to use, whatever was asked for.
inline Sequence usable(int length, double pattern) {
    Sequence sequence;
    sequence.length = std::min(std::max(length, 1), kLongest);
    const double most = static_cast<double>((1u << sequence.length) - 1u);
    sequence.pattern = static_cast<uint32_t>(pattern >= 0.0 && pattern <= most ? pattern : 0.0);
    return sequence;
}

constexpr double kAway = 1e6;    // a run that gets this far from 0 has flown away
constexpr double kLeast = 1e-9;  // the least stretch counted: the logarithm of nothing is no number
constexpr double kStart = 0.5;   // where every run starts: the top of the hump

struct Measured {
    bool away = false;      // the run flew away: there is no exponent
    double exponent = 0.0;  // the Lyapunov exponent, in natural logarithms
};

// The exponent at (a, b): `warm` goes for the run to find where it settles, then `goes` measured.
// (The picture's runs all start at kStart. Where a rule can settle in more than one way, the
// start decides which, and with it the exponent.)
inline Measured exponentAt(const Sequence& sequence, double a, double b, int warm, int goes, double start = kStart) {
    double x = start, sum = 0.0;
    int letter = 0;
    for (int i = 0; i < warm + goes; ++i) {
        const double r = (sequence.pattern >> letter) & 1u ? b : a;
        if (i >= warm) sum += std::log(std::max(std::fabs(r * (1.0 - 2.0 * x)), kLeast));
        x = r * x * (1.0 - x);
        if (!(std::fabs(x) < kAway)) return {true, 0.0};
        letter = letter + 1 == sequence.length ? 0 : letter + 1;
    }
    return {false, sum / std::max(goes, 1)};
}

// How the picture's number holds the exponent. The canvas colours a number of 0 or more and
// paints anything below 0 black; it can also sort numbers into groups, each with its own stretch
// of the palette. So: below 0 for a run that flew away; the size of the exponent, times
// kPerUnit, for order; kGroup more than that for chaos.
constexpr double kPerUnit = 100.0;
constexpr double kGroup = 1000.0;
// Exponents further from 0 than this are shown as this. (It is where order's colours, going
// from amber, reach the palette's black: further would carry the fastest-settling threads on
// round the palette into the colours that mean chaos.)
constexpr double kMostSize = 2.5;

inline double fieldValue(const Measured& measured) {
    if (measured.away) return -1.0;
    const double size = std::min(std::fabs(measured.exponent), kMostSize) * kPerUnit;
    return measured.exponent < 0.0 ? size : kGroup + size;
}

// ...and back: false if the number says the run flew away.
inline bool exponentOf(double value, double& exponent) {
    if (value < 0.0) return false;
    exponent = value < kGroup ? -value / kPerUnit : (value - kGroup) / kPerUnit;
    return true;
}

}  // namespace uc::modules::lyapunov
