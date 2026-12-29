#include "kit/BigFixed.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace uc {

namespace {

const double kTwo32 = 4294967296.0;

}  // namespace

BigFixed::BigFixed(double value) {
    if (!(value == value) || value == 0.0) return;  // not a number, or nothing
    negative_ = value < 0.0;
    double size = std::fabs(value);
    if (size >= kTwo32) {
        piece_.fill(0xFFFFFFFFu);  // as large as it gets
        return;
    }
    // A double is 53 bits somewhere along the line: each is put where it belongs.
    int exponent = 0;
    const double fraction = std::frexp(size, &exponent);  // size = fraction * 2^exponent, fraction in [0.5, 1)
    const uint64_t bits = static_cast<uint64_t>(std::ldexp(fraction, 53));
    for (int i = 0; i < 53; ++i) {
        if (!((bits >> i) & 1u)) continue;
        const int power = exponent - 53 + i;  // this bit is worth 2^power
        const int below = 31 - power;         // how many bits below the top of the whole part
        if (below < 0 || below >= kPieces * 32) continue;
        piece_[static_cast<size_t>(below / 32)] |= 1u << (31 - below % 32);
    }
}

double BigFixed::toDouble() const {
    size_t first = 0;
    while (first < kPieces && piece_[first] == 0) ++first;
    if (first == kPieces) return 0.0;
    // Three pieces from the first that is not empty: 64 bits or more of the number, which is all a
    // double can hold.
    double size = 0.0;
    for (size_t i = first; i < first + 3 && i < kPieces; ++i) size += std::ldexp(static_cast<double>(piece_[i]), -32 * static_cast<int>(i));
    return negative_ ? -size : size;
}

bool BigFixed::isZero() const {
    for (const uint32_t piece : piece_)
        if (piece) return false;
    return true;
}

BigFixed BigFixed::operator-() const {
    BigFixed result = *this;
    result.negative_ = !negative_;
    return result;
}

int BigFixed::compareSizes(const BigFixed& a, const BigFixed& b) {
    for (size_t i = 0; i < kPieces; ++i)
        if (a.piece_[i] != b.piece_[i]) return a.piece_[i] < b.piece_[i] ? -1 : 1;
    return 0;
}

BigFixed operator+(const BigFixed& a, const BigFixed& b) {
    BigFixed result;
    if (a.negative_ == b.negative_) {
        uint64_t carry = 0;
        for (size_t i = BigFixed::kPieces; i-- > 0;) {
            const uint64_t sum = static_cast<uint64_t>(a.piece_[i]) + b.piece_[i] + carry;
            result.piece_[i] = static_cast<uint32_t>(sum);
            carry = sum >> 32;
        }
        if (carry) result.piece_.fill(0xFFFFFFFFu);  // too large for the whole part
        result.negative_ = a.negative_;
        return result;
    }
    // Opposite signs: the smaller size is taken from the larger, and the larger's sign is the answer's.
    const int order = BigFixed::compareSizes(a, b);
    if (order == 0) return result;
    const BigFixed& larger = order > 0 ? a : b;
    const BigFixed& smaller = order > 0 ? b : a;
    int64_t borrow = 0;
    for (size_t i = BigFixed::kPieces; i-- > 0;) {
        int64_t difference = static_cast<int64_t>(larger.piece_[i]) - smaller.piece_[i] - borrow;
        borrow = difference < 0 ? 1 : 0;
        if (difference < 0) difference += static_cast<int64_t>(1) << 32;
        result.piece_[i] = static_cast<uint32_t>(difference);
    }
    result.negative_ = larger.negative_;
    return result;
}

BigFixed operator-(const BigFixed& a, const BigFixed& b) {
    return a + (-b);
}

bool operator==(const BigFixed& a, const BigFixed& b) {
    if (BigFixed::compareSizes(a, b) != 0) return false;
    return a.negative_ == b.negative_ || a.isZero();
}

bool operator<(const BigFixed& a, const BigFixed& b) {
    const bool aNegative = a.isNegative(), bNegative = b.isNegative();
    if (aNegative != bNegative) return aNegative;
    const int order = BigFixed::compareSizes(a, b);
    return aNegative ? order > 0 : order < 0;
}

BigFixed BigFixed::multiply(const BigFixed& a, const BigFixed& b, int fraction) {
    const int kept = fraction < 1 ? 1 : fraction > kFraction ? kFraction : fraction;
    // Long multiplication, a row for each piece of a. Piece i of a times piece j of b lands in place
    // i + j. One place beyond the last kept is worked out too, so that what it carries up is not lost.
    const int last = kept + 1;
    uint32_t place[kPieces + 2] = {};
    for (int i = kept; i >= 0; --i) {
        const uint64_t ai = a.piece_[static_cast<size_t>(i)];
        if (ai == 0) continue;
        uint64_t carry = 0;
        for (int j = last - i < kept ? last - i : kept; j >= 0; --j) {
            const uint64_t t = ai * b.piece_[static_cast<size_t>(j)] + place[i + j] + carry;  // cannot overflow 64 bits
            place[i + j] = static_cast<uint32_t>(t);
            carry = t >> 32;
        }
        for (int k = i - 1; carry && k >= 0; --k) {
            const uint64_t t = static_cast<uint64_t>(place[k]) + carry;
            place[k] = static_cast<uint32_t>(t);
            carry = t >> 32;
        }
        // (Anything carried out of the whole part is lost: the product was too large to hold.)
    }
    BigFixed result;
    for (int i = 0; i <= kept; ++i) result.piece_[static_cast<size_t>(i)] = place[i];
    result.negative_ = a.negative_ != b.negative_;
    return result;
}

BigFixed BigFixed::doubled() const {
    return *this + *this;
}

BigFixed BigFixed::cut(int fraction) const {
    BigFixed result = *this;
    for (int i = (fraction < 0 ? 0 : fraction) + 1; i < kPieces; ++i) result.piece_[static_cast<size_t>(i)] = 0;
    return result;
}

std::string BigFixed::decimal(int digits) const {
    std::string text = isNegative() ? "-" : "";
    text += std::to_string(piece_[0]);
    if (digits <= 0) return text;
    text += '.';
    // The fraction times a thousand million: what comes out above the point is the next nine digits.
    std::array<uint32_t, kPieces> rest = piece_;
    for (int written = 0; written < digits; written += 9) {
        uint64_t carry = 0;
        for (size_t i = kPieces; i-- > 1;) {
            const uint64_t t = static_cast<uint64_t>(rest[i]) * 1000000000u + carry;
            rest[i] = static_cast<uint32_t>(t);
            carry = t >> 32;
        }
        char nine[16];
        snprintf(nine, sizeof(nine), "%09u", static_cast<unsigned>(carry));
        text.append(nine, static_cast<size_t>(digits - written < 9 ? digits - written : 9));
    }
    return text;
}

bool BigFixed::fromDecimal(const std::string& text, BigFixed& out) {
    size_t at = 0;
    bool negative = false;
    if (at < text.size() && (text[at] == '-' || text[at] == '+')) negative = text[at++] == '-';
    const size_t wholeStart = at;
    uint64_t whole = 0;
    while (at < text.size() && text[at] >= '0' && text[at] <= '9') {
        whole = whole * 10 + static_cast<uint64_t>(text[at++] - '0');
        if (whole > 0xFFFFFFFFull) whole = 0xFFFFFFFFull;
    }
    const size_t wholeDigits = at - wholeStart;
    size_t fractionStart = at, fractionEnd = at;
    if (at < text.size() && text[at] == '.') {
        fractionStart = ++at;
        while (at < text.size() && text[at] >= '0' && text[at] <= '9') ++at;
        fractionEnd = at;
    }
    if (at != text.size() || (wholeDigits == 0 && fractionEnd == fractionStart)) return false;

    // The fraction, from its last digits to its first, nine at a time: put them above the point and
    // divide the lot by a thousand million. One piece more than is kept is worked with (`below`), to
    // know which way the number that is kept was rounded.
    BigFixed result;
    uint32_t below = 0;
    bool inexact = false;
    size_t end = fractionEnd;
    while (end > fractionStart) {
        // (The first group taken is whatever is left over after whole nines, counted from the point.)
        const size_t length = (end - fractionStart) % 9 == 0 ? 9 : (end - fractionStart) % 9;
        uint32_t group = 0;
        for (size_t i = end - length; i < end; ++i) group = group * 10 + static_cast<uint32_t>(text[i] - '0');
        for (size_t i = length; i < 9; ++i) group *= 10;  // a short last group is its digits followed by noughts
        end -= length;
        uint64_t remainder = group;
        for (size_t i = 1; i < kPieces; ++i) {
            const uint64_t t = (remainder << 32) | result.piece_[i];
            result.piece_[i] = static_cast<uint32_t>(t / 1000000000u);
            remainder = t % 1000000000u;
        }
        const uint64_t t = (remainder << 32) | below;
        below = static_cast<uint32_t>(t / 1000000000u);
        if (t % 1000000000u != 0) inexact = true;
    }
    // Digits that do not fit are rounded away from nought, never towards it: the number is then no
    // smaller than the text says, and writing it out again (which cuts digits off) gives the same
    // text. Cut short instead, each reading and writing of a file would lower its last digit by one.
    if (inexact || below != 0) {
        const int up = below == 0xFFFFFFFFu ? 2 : 1;  // (the piece below may itself be one short)
        uint64_t carry = static_cast<uint64_t>(up);
        for (size_t i = kPieces; i-- > 1 && carry != 0;) {
            const uint64_t t = static_cast<uint64_t>(result.piece_[i]) + carry;
            result.piece_[i] = static_cast<uint32_t>(t);
            carry = t >> 32;
        }
        whole = std::min<uint64_t>(whole + carry, 0xFFFFFFFFull);
    }
    result.piece_[0] = static_cast<uint32_t>(whole);
    result.negative_ = negative;
    out = result;
    return true;
}

}  // namespace uc
