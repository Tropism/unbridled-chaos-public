// The double pendulum's field: for each pair of starting angles (across, the upper arm's; up
// and down, the lower arm's), how long the pendulum swings before an arm first goes over the
// top. The same sums as Swing.h, in single precision.

#include "kit/shaders/field_view.hlsli"

cbuffer DoublePendulum : register(b1) {
    float uStride;  // the length of one step, in the pendulum's own time
    int uStrides;   // how many steps it is watched for
    float2 uSpare;
};

static const float kPi = 3.14159265358979323846;
static const float kPerUnit = 10.0;

void rates(float a, float b, float p, float q, out float pRate, out float qRate) {
    const float apart = a - b;
    const float sine = sin(apart), cosine = cos(apart);
    const float under = 3.0 - cos(2.0 * apart);
    pRate = (-3.0 * sin(a) - sin(a - 2.0 * b) - 2.0 * sine * (q * q + p * p * cosine)) / under;
    qRate = (2.0 * sine * (2.0 * p * p + 2.0 * cos(a) + q * q * cosine)) / under;
}

float wrapped(float angle) {
    const float turn = 2.0 * kPi;
    return angle - turn * floor((angle + kPi) / turn);
}

float main(float4 position : SV_Position) : SV_Target {
    const real2 start = fieldPoint(position);
    float a = wrapped((float)start.x), b = wrapped((float)start.y);
    float p = 0.0, q = 0.0;
    const float stride = uStride, halfway = uStride * 0.5, sixth = uStride / 6.0;
    int flipped = -1;
    [loop] for (int i = 0; i < uStrides; ++i) {
        float p1, q1, p2, q2, p3, q3, p4, q4;
        rates(a, b, p, q, p1, q1);
        rates(a + halfway * p, b + halfway * q, p + halfway * p1, q + halfway * q1, p2, q2);
        rates(a + halfway * (p + halfway * p1), b + halfway * (q + halfway * q1), p + halfway * p2, q + halfway * q2, p3, q3);
        rates(a + stride * (p + halfway * p2), b + stride * (q + halfway * q2), p + stride * p3, q + stride * q3, p4, q4);
        a += stride * (p + sixth * (p1 + p2 + p3));
        b += stride * (q + sixth * (q1 + q2 + q3));
        p += sixth * (p1 + 2.0 * p2 + 2.0 * p3 + p4);
        q += sixth * (q1 + 2.0 * q2 + 2.0 * q3 + q4);
        if (abs(a) > kPi || abs(b) > kPi) {
            flipped = i + 1;
            break;
        }
    }
    // Never, in the time watched: black.
    if (flipped < 0) return -1.0;
    return flipped * uStride * kPerUnit;
}
