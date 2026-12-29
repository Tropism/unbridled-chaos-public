// Newton's method with its roots put anywhere: for each pixel, which root the guesses from its
// point reach, and how many goes that took. The value is root * 1024 + goes (smoothed), or -1 if
// they never arrived. The same sums as fieldValue in Roots.h; the tests check that the two agree.

#include "kit/shaders/field_view.hlsli"

cbuffer Roots : register(b1) {
    float4 uRoots[8];  // each root: x, y, how many times over it is one, nothing
    int uCount;        // how many of them there are
    int uGoes;         // how many goes to try
    float uStride;     // how much of Newton's step is taken each go
    float uSpare;
};

static const float kGroup = 1024.0;
static const float kClose = 1e-6;  // a guess nearer a root than this (the distance squared) has arrived

float main(float4 position : SV_Position) : SV_Target {
    real2 p = fieldPoint(position);
    real x = p.x, y = p.y;
    float before = 1.0;
    [loop] for (int n = 0; n <= uGoes; n++) {
        // The nearest root, and the sum of 1 / (z - root) over them all, which is p'/p.
        int nearest = 0;
        float least = 3e38;
        real sumX = 0.0, sumY = 0.0;
        [loop] for (int k = 0; k < uCount; k++) {
            real dx = x - (real)uRoots[k].x, dy = y - (real)uRoots[k].y;
            real m = dx * dx + dy * dy;
            float d = (float)m;
            if (d < least) {
                least = d;
                nearest = k;
            }
            if (m > 0.0) {
                real weight = (real)uRoots[k].z / m;
                sumX += weight * dx;
                sumY -= weight * dy;
            }
        }
        if (least < kClose) {
            float part = 0.0;
            if (n > 0 && least > 0.0 && before > least) part = (log(before) - log(kClose)) / (log(before) - log(least));
            part = saturate(part);
            float taken = n > 0 ? (float)(n - 1) + part : 0.0;
            return (float)nearest * kGroup + min(taken, kGroup - 1.0);
        }
        if (n == uGoes) break;
        before = least;
        real size = sumX * sumX + sumY * sumY;
        if (!(size > 0.0)) return -1.0;
        x -= (real)uStride * sumX / size;
        y += (real)uStride * sumY / size;
    }
    return -1.0;
}
