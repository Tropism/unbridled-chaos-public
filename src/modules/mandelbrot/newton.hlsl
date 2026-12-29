// Newton's method for z^n = 1: for each pixel, which root its point settles on and how many steps it
// took. The value is root * 1024 + steps (smoothed), or -1 if it never settled. The same calculation
// as newtonValue in Formula.h; the tests check that the two agree.

#include "kit/shaders/field_view.hlsli"

cbuffer Mandelbrot : register(b1) {
    int uIterations;  // how many steps to try
    int uPower;       // n: how many roots
    int2 uSpare;
};

static const float kGroup = 1024.0;
static const float kClose = 1e-3;  // a step shorter than this (squared) means the point has arrived

float main(float4 position : SV_Position) : SV_Target {
    real2 p = fieldPoint(position);
    real x = p.x, y = p.y;
    float before = 1.0;  // the step before, squared
    float size = 1.0;
    bool arrived = false;
    int n = 0;
    [loop] for (n = 0; n < uIterations; n++) {
        // Through 1/z, which fades to nothing for far points, and not z^(n-1), which overflows (see Formula.h).
        real m = x * x + y * y;
        if (!(m > 0.0)) return -1.0;  // at z = 0 no step can be taken
        real ux = x / m, uy = -y / m;
        real wr = ux, wi = uy;  // (1/z)^(n-1)
        [loop] for (int k = 2; k < uPower; k++) {
            real t = wr * ux - wi * uy;
            wi = wr * uy + wi * ux;
            wr = t;
        }
        real nx = ((real)(uPower - 1) * x + wr) / (real)uPower;
        real ny = ((real)(uPower - 1) * y + wi) / (real)uPower;
        size = (float)((nx - x) * (nx - x) + (ny - y) * (ny - y));
        x = nx;
        y = ny;
        if (size < kClose) {
            arrived = true;
            break;
        }
        before = size;
    }
    if (!arrived) return -1.0;

    float fraction = 0.0;
    if (size > 0.0) fraction = (log(kClose) - log(before)) / (log(size) - log(before));
    fraction = saturate(fraction);
    float turn = atan2((float)y, (float)x) / 6.2831853;
    float root = floor(turn * (float)uPower + 0.5);
    if (root < 0.0) root += (float)uPower;
    if (root >= (float)uPower) root -= (float)uPower;
    return root * kGroup + min((float)n + fraction, kGroup - 1.0);
}
