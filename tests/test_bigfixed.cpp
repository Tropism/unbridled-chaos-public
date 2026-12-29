// Numbers with hundreds of digits (kit/BigFixed.h), for views too deep for a double.
#include "kit/BigFixed.h"

#include "doctest.h"

#include <cmath>
#include <random>

using uc::BigFixed;

TEST_CASE("big numbers: a double goes in and comes out unchanged") {
    for (const double value :
         {0.0, 1.0, -1.0, 0.5, -0.75, 3.0, 1234567.890625, -2.0, 1e-5, -1e-30, 1e-300, 4294967295.0, 0.1, -0.7436438870371587}) {
        CAPTURE(value);
        CHECK(BigFixed(value).toDouble() == value);
    }
    CHECK(BigFixed(std::nan("")).isZero());
    CHECK(BigFixed(1e20).toDouble() >= 4294967295.0);  // too large: the largest there is
    CHECK(BigFixed(-0.0).isZero());
    CHECK_FALSE(BigFixed(-0.0).isNegative());
    CHECK(BigFixed(-1e-200).isNegative());
}

TEST_CASE("big numbers: sums and differences are exact where doubles are not") {
    // 1 + 1e-100 is 1 in doubles. Here the small part survives and can be taken out again.
    const BigFixed one(1.0), tiny(1e-100);
    const BigFixed sum = one + tiny;
    CHECK(sum != one);
    CHECK((sum - one).toDouble() == 1e-100);
    CHECK((sum - tiny) == one);
    CHECK((one - sum).toDouble() == -1e-100);

    // Signs every way round.
    CHECK((BigFixed(2.5) + BigFixed(-4.0)).toDouble() == -1.5);
    CHECK((BigFixed(-2.5) + BigFixed(4.0)).toDouble() == 1.5);
    CHECK((BigFixed(-2.5) - BigFixed(4.0)).toDouble() == -6.5);
    CHECK((BigFixed(2.5) - BigFixed(2.5)).isZero());
    CHECK((-BigFixed(2.5)).toDouble() == -2.5);
    CHECK(BigFixed(0.75).doubled().toDouble() == 1.5);

    // A borrow that runs nearly the whole length: 1 - 2^-1000 and back.
    const BigFixed sliver(std::ldexp(1.0, -1000));
    const BigFixed nearly = one - sliver;
    CHECK(nearly.toDouble() == 1.0);  // (to a double's eye)
    CHECK(nearly != one);
    CHECK(nearly + sliver == one);

    // Order.
    CHECK(BigFixed(-1.0) < BigFixed(0.5));
    CHECK(nearly < one);
    CHECK(-one < -nearly);
    CHECK_FALSE(one < one);
    CHECK(BigFixed(0.0) == -BigFixed(0.0));
}

TEST_CASE("big numbers: products agree with doubles, and with themselves beyond a double's reach") {
    std::mt19937_64 dice(20261227);
    std::uniform_real_distribution<double> spread(-300.0, 300.0);
    for (int i = 0; i < 2000; ++i) {
        const double a = spread(dice), b = spread(dice);
        const double product = BigFixed::multiply(BigFixed(a), BigFixed(b)).toDouble();
        CAPTURE(a);
        CAPTURE(b);
        CHECK(product == doctest::Approx(a * b).epsilon(1e-14));
    }
    // (1 + e)(1 - e) = 1 - e*e, with e far below a double's last bit.
    const BigFixed one(1.0), e(std::ldexp(1.0, -200));
    const BigFixed product = BigFixed::multiply(one + e, one - e);
    CHECK((one - product).toDouble() == std::ldexp(1.0, -400));
    // Small times small.
    CHECK(BigFixed::multiply(BigFixed(3e-120), BigFixed(-2e-130)).toDouble() == doctest::Approx(-6e-250).epsilon(1e-14));
    // By nothing, and the sign of nothing.
    CHECK(BigFixed::multiply(BigFixed(-3.0), BigFixed(0.0)).isZero());
    CHECK_FALSE(BigFixed::multiply(BigFixed(-3.0), BigFixed(0.0)).isNegative());
}

TEST_CASE("big numbers: a product worked out to fewer pieces is right as far as it goes") {
    std::mt19937_64 dice(7);
    std::uniform_real_distribution<double> spread(-2.0, 2.0);
    for (int i = 0; i < 200; ++i) {
        // Numbers with digits all the way down: a double plus much smaller doubles.
        const BigFixed a = BigFixed(spread(dice)) + BigFixed(spread(dice) * 1e-40) + BigFixed(spread(dice) * 1e-90);
        const BigFixed b = BigFixed(spread(dice)) + BigFixed(spread(dice) * 1e-40) + BigFixed(spread(dice) * 1e-90);
        const BigFixed full = BigFixed::multiply(a, b);
        for (const int pieces : {2, 5, 12, 30}) {
            const BigFixed some = BigFixed::multiply(a, b, pieces);
            // Wrong by no more than a few of the last piece kept (what was not looked at, times at most 2 each way).
            const double error = std::fabs((some - full).toDouble());
            CAPTURE(pieces);
            CHECK(error <= 16.0 * std::ldexp(1.0, -32 * pieces));
            CHECK(some.cut(pieces) == some);  // and nothing beyond it
        }
    }
}

TEST_CASE("big numbers: decimal digits out and back") {
    BigFixed read;
    REQUIRE(BigFixed::fromDecimal("-0.75", read));
    CHECK(read.toDouble() == -0.75);
    REQUIRE(BigFixed::fromDecimal("3", read));
    CHECK(read.toDouble() == 3.0);
    REQUIRE(BigFixed::fromDecimal("+.5", read));
    CHECK(read.toDouble() == 0.5);
    REQUIRE(BigFixed::fromDecimal("2.", read));
    CHECK(read.toDouble() == 2.0);
    REQUIRE(BigFixed::fromDecimal("0.1", read));
    CHECK(read.toDouble() == 0.1);
    CHECK(BigFixed(-0.75).decimal(4) == "-0.7500");
    CHECK(BigFixed(12.0).decimal(0) == "12");
    CHECK(BigFixed(0.1).decimal(20) == "0.10000000000000000555");  // what the double nearest 0.1 really is

    for (const char* bad : {"", "-", ".", "1e5", "0.5x", " 1", "1 ", "--1", "1.2.3", "abc"}) {
        CAPTURE(bad);
        BigFixed untouched(7.0);
        CHECK_FALSE(BigFixed::fromDecimal(bad, untouched));
        CHECK(untouched.toDouble() == 7.0);
    }

    // Three hundred digits: out, back, and out again gives the same digits.
    const std::string third = "0." + std::string(300, '3');
    REQUIRE(BigFixed::fromDecimal(third, read));
    CHECK(read.decimal(299) == third.substr(0, 301));
    CHECK(read.decimal(300) == third);

    // Text that is read and written again comes out as it went in, to the last digit, however often:
    // a scene file does not change by being opened and saved.
    CHECK(BigFixed::fromDecimal("0.1", read));
    CHECK(read.decimal(1) == "0.1");
    CHECK(read.decimal(5) == "0.10000");
    uint32_t seed = 12345;
    for (int trial = 0; trial < 200; ++trial) {
        seed = seed * 1664525u + 1013904223u;
        const int digits = 1 + static_cast<int>((seed >> 8) % 335);
        std::string text = (trial % 3 == 0) ? "-" : "";
        text += std::to_string((seed >> 20) % 3) + ".";
        for (int i = 0; i < digits; ++i) {
            seed = seed * 1664525u + 1013904223u;
            text += static_cast<char>('0' + (trial % 7 == 0 ? 9 : (seed >> 16) % 10));  // some all nines: the hardest to round
        }
        if (text.find_first_not_of("-0.") == std::string::npos) continue;  // "-0.000" is written "0.000"
        CAPTURE(text);
        REQUIRE(BigFixed::fromDecimal(text, read));
        const std::string once = read.decimal(digits);
        CHECK(once == text);
        BigFixed again;
        REQUIRE(BigFixed::fromDecimal(once, again));
        CHECK(again == read);
        // And with fewer digits than it has, the text settles after one writing.
        const int fewer = 1 + digits / 2;
        const std::string cut = read.decimal(fewer);
        REQUIRE(BigFixed::fromDecimal(cut, again));
        CHECK(again.decimal(fewer) == cut);
    }
    REQUIRE(BigFixed::fromDecimal(third, read));
    // And a third times three is one, short by about the last digit.
    const BigFixed three = BigFixed::multiply(read, BigFixed(3.0));
    const double shortfall = (BigFixed(1.0) - three).toDouble();
    CHECK(shortfall > 0.0);
    CHECK(shortfall < 1e-299);

    // A deep place survives the round trip to well below its own scale.
    const BigFixed place = BigFixed(-0.7436438870371587) + BigFixed(3.3e-120) + BigFixed(-1.7e-250);
    BigFixed again;
    REQUIRE(BigFixed::fromDecimal(place.decimal(300), again));
    CHECK(std::fabs((again - place).toDouble()) < 1e-299);
}
