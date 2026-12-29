// The field for the Mandelbrot family: for each pixel, how many steps its point takes to escape
// (smoothed), or -1 if it never does. The same calculation as Formula.h; the tests check that the two agree.
//
// Compiled once for each rule (UC_FORMULA: 0 Mandelbrot, 1 Multibrot, 2 Burning Ship), each in single
// and double precision.

#include "kit/shaders/field_view.hlsli"

#ifndef UC_FORMULA
#define UC_FORMULA 0
#endif

cbuffer Mandelbrot : register(b1) {
    int uIterations;  // how many steps to try before deciding a point is inside
    int uPower;       // for Multibrot: z is raised to this
    int uJulia;       // 0: the map (each pixel is a c, z starts at 0). 1: a Julia set (each pixel is a starting z, c is uC).
    int uSpare;
#ifdef UC_DOUBLE
    double2 uC;  // a Julia set's constant
#else
    uint4 uCBits;  // the same 16 bytes, which single precision cannot read
#endif
    float2 uCF;
    float2 uSpare2;
};

float main(float4 position : SV_Position) : SV_Target {
    real2 p = fieldPoint(position);
    real2 c = p;
    real x = 0.0, y = 0.0;
    if (uJulia != 0) {
        x = p.x;
        y = p.y;
#ifdef UC_DOUBLE
        c = uC;
#else
        c = uCF;
#endif
    }
#if UC_FORMULA == 0
    else {
        // The heart-shaped body and the disc to its left are known to be inside.
        real q = (c.x - 0.25) * (c.x - 0.25) + c.y * c.y;
        if (q * (q + (c.x - 0.25)) <= 0.25 * c.y * c.y) return -1.0;
        if ((c.x + 1.0) * (c.x + 1.0) + c.y * c.y <= 0.0625) return -1.0;
    }
#endif

    real x2 = x * x, y2 = y * y;
    int n = 0;
    [loop] for (n = 0; n < uIterations; n++) {
#if UC_FORMULA == 1
        real zr = x, zi = y;  // z, multiplied by itself uPower - 1 times
        [loop] for (int k = 1; k < uPower; k++) {
            real t = zr * x - zi * y;
            zi = zr * y + zi * x;
            zr = t;
        }
        x = zr + c.x;
        y = zi + c.y;
#elif UC_FORMULA == 2
        real xy = x * y;
        y = -2.0 * (xy < 0.0 ? -xy : xy) + c.y;
        x = x2 - y2 + c.x;
#else
        y = 2.0 * x * y + c.y;
        x = x2 - y2 + c.x;
#endif
        x2 = x * x;
        y2 = y * y;
        if (x2 + y2 > 65536.0) break;
    }
    if (n >= uIterations) return -1.0;

    float distanceSquared = (float)(x2 + y2);
    float smooth = log2(0.5 * log2(distanceSquared));
#if UC_FORMULA == 1
    smooth /= log2((float)uPower);  // a higher power throws points outwards faster
#endif
    return max(0.0, (float)(n + 1) + 1.0 - smooth);
}
