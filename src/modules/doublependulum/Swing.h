#pragma once
// The double pendulum's sums: two bobs of the same weight on two weightless arms of the same
// length, the second arm hung from the first bob. Angles are measured from hanging straight
// down, anticlockwise, in radians; time in units of the square root of (arm's length / gravity),
// so that neither the length nor gravity appears.
//
// Written for any kind of number, so that the tests can run the very sums the graphics card
// runs (in single precision) and the pendulums drawn swinging can use double.
#include <cmath>

namespace uc::modules::doublependulum {

constexpr double kPi = 3.14159265358979323846;
// The picture's number is the time until an arm first goes over the top, times this.
const float kPerUnit = 10.0f;

// How fast the two arms' speeds are changing: `a` and `b` are the upper and lower arms'
// angles, `p` and `q` their speeds.
template <typename Real>
void rates(Real a, Real b, Real p, Real q, Real& pRate, Real& qRate) {
    const Real apart = a - b;
    const Real sine = std::sin(apart), cosine = std::cos(apart);
    const Real under = Real(3) - std::cos(Real(2) * apart);
    pRate = (Real(-3) * std::sin(a) - std::sin(a - Real(2) * b) - Real(2) * sine * (q * q + p * p * cosine)) / under;
    qRate = (Real(2) * sine * (Real(2) * p * p + Real(2) * std::cos(a) + q * q * cosine)) / under;
}

// The pendulum a moment later: one step of the classical Runge-Kutta method, `step` long.
template <typename Real>
void stepped(Real& a, Real& b, Real& p, Real& q, Real step) {
    Real p1, q1, p2, q2, p3, q3, p4, q4;
    const Real half = step * Real(0.5);
    rates(a, b, p, q, p1, q1);
    rates(a + half * p, b + half * q, p + half * p1, q + half * q1, p2, q2);
    rates(a + half * (p + half * p1), b + half * (q + half * q1), p + half * p2, q + half * q2, p3, q3);
    rates(a + step * (p + half * p2), b + step * (q + half * q2), p + step * p3, q + step * q3, p4, q4);
    const Real sixth = step / Real(6);
    a += step * (p + sixth * (p1 + p2 + p3));
    b += step * (q + sixth * (q1 + q2 + q3));
    p += sixth * (p1 + Real(2) * p2 + Real(2) * p3 + p4);
    q += sixth * (q1 + Real(2) * q2 + Real(2) * q3 + q4);
}

// An angle brought to between half a turn clockwise and half a turn anticlockwise of
// hanging down: the same place, however many times round it was written.
template <typename Real>
Real wrapped(Real angle) {
    const Real turn = Real(2) * Real(kPi);
    return angle - turn * std::floor((angle + Real(kPi)) / turn);
}

// The pendulum's energy, which stays the same as it swings: 0 is both bobs level with the
// pivot and still, -3 is hanging at rest.
template <typename Real>
Real energy(Real a, Real b, Real p, Real q) {
    return p * p + Real(0.5) * q * q + p * q * std::cos(a - b) - Real(2) * std::cos(a) - std::cos(b);
}

// Held still at these two angles, the pendulum has too little energy for either arm ever to
// go over the top. (The least it takes is the lower arm standing straight up on a hanging
// upper arm: an energy of -1.)
template <typename Real>
bool cannotFlip(Real a, Real b) {
    return Real(2) * std::cos(a) + std::cos(b) > Real(1);
}

// Let go from rest at these two angles and watched for `steps` steps: after how many of them
// an arm first goes over the top (its angle passes half a turn either way), or -1 if neither
// does in that time.
template <typename Real>
int flipsAfter(Real a, Real b, Real step, int steps) {
    a = wrapped(a);
    b = wrapped(b);
    Real p = 0, q = 0;
    for (int i = 0; i < steps; ++i) {
        stepped(a, b, p, q, step);
        if (std::fabs(a) > Real(kPi) || std::fabs(b) > Real(kPi)) return i + 1;
    }
    return -1;
}

}  // namespace uc::modules::doublependulum
