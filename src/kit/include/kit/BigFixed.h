#pragma once
#include <array>
#include <cstdint>
#include <string>

namespace uc {

// A number with a whole part and a very long fraction, for places too deep in a picture for ordinary
// arithmetic: a double runs out of digits about sixteen in, and this goes on for more than three
// hundred. It is a sign and a size; the size is 36 pieces of 32 bits, the first the whole part (up to
// about four thousand million) and the rest the fraction, most significant first.
//
// Sums are exact (the whole part is not allowed to overflow: it stops at its largest). Products drop
// what falls beyond the last piece kept.
class BigFixed {
public:
    static constexpr int kFraction = 35;           // pieces after the point: 1,120 bits, about 337 decimal digits
    static constexpr int kPieces = kFraction + 1;  // and the whole part before them

    BigFixed() = default;
    // Exactly the double, except that bits finer than the last piece are dropped, a size too large
    // for the whole part becomes the largest there is, and something that is not a number becomes 0.
    explicit BigFixed(double value);
    // The nearest double (to within its last bit).
    double toDouble() const;

    bool isZero() const;
    bool isNegative() const { return negative_ && !isZero(); }

    BigFixed operator-() const;
    friend BigFixed operator+(const BigFixed& a, const BigFixed& b);
    friend BigFixed operator-(const BigFixed& a, const BigFixed& b);
    BigFixed& operator+=(const BigFixed& other) { return *this = *this + other; }
    BigFixed& operator-=(const BigFixed& other) { return *this = *this - other; }
    friend bool operator==(const BigFixed& a, const BigFixed& b);
    friend bool operator!=(const BigFixed& a, const BigFixed& b) { return !(a == b); }
    friend bool operator<(const BigFixed& a, const BigFixed& b);

    // The product, worked out to `fraction` pieces after the point (from 1 to kFraction): pieces of
    // a and b beyond that are not looked at, and the answer has nothing beyond it. Fewer pieces are
    // much quicker: the work goes with the square of the number kept.
    static BigFixed multiply(const BigFixed& a, const BigFixed& b, int fraction = kFraction);
    // Twice the number.
    BigFixed doubled() const;
    // The number with everything beyond `fraction` pieces after the point dropped.
    BigFixed cut(int fraction) const;

    // In decimal, with this many digits after the point (the rest dropped, not rounded): "-0.7436438870".
    std::string decimal(int digits) const;
    // Reads "-0.7436438870", "3", "+.5": an optional sign, digits, and optionally a point and more
    // digits; nothing else (no exponent). False, leaving `out` alone, for anything else.
    static bool fromDecimal(const std::string& text, BigFixed& out);

private:
    static int compareSizes(const BigFixed& a, const BigFixed& b);

    bool negative_ = false;
    std::array<uint32_t, kPieces> piece_{};
};

// A point of the plane held to that many digits.
struct BigPoint {
    BigFixed x, y;
    bool isZero() const { return x.isZero() && y.isZero(); }
};
inline bool operator==(const BigPoint& a, const BigPoint& b) {
    return a.x == b.x && a.y == b.y;
}
inline bool operator!=(const BigPoint& a, const BigPoint& b) {
    return !(a == b);
}

}  // namespace uc
