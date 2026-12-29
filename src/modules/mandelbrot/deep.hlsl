// The Mandelbrot set, its higher powers and their Julia sets, far past where double precision
// gives out.
//
// On the map a pixel's point c is the reference point C plus a tiny offset d0, and its z at each
// step is the reference path's Z (worked out beforehand with hundreds of digits: DeepReference.h)
// plus a small difference d. Putting Z + d and C + d0 into z * z + c gives the rule for d alone:
//
//     d  ->  (2 * Z + d) * d + d0
//
// in which nothing needs more digits than a double has: the long numbers have cancelled out. That is
// "perturbation". For a higher power p the same cancelling gives
//
//     d  ->  d * (z^(p-1) + z^(p-2) * Z + ... + Z^(p-1)) + d0        (z being Z + d)
//
// It goes wrong only if z comes much closer to 0 than Z is, for then d is nearly -Z and its digits
// are used up cancelling it. So whenever z is smaller than d, the pixel is measured afresh from the
// start of the path, where Z is 0 and so d is simply z: "rebasing". The same is done if the path
// runs out, having escaped before the pixel did. With that, one path serves every pixel of the picture.
//
// In a Julia set c is the same for every pixel, and it is where z starts that differs: the path is
// that of the picture's own point, d begins as the pixel's offset from it, and nothing is added
// at each step. That path does not start at 0, so it cannot be the one to measure afresh from.
// A second path follows it in the table: the path of 0 itself under the same c. A pixel is measured
// from the first until z is smaller than d (or the first runs out), and from the second ever after.
// (A Julia set's paths need more digits than the pixel's size says wherever the picture passes
// close to 0 on the way, since nothing is added at each step to keep its pixels apart: leanBits
// in DeepReference.h.)
//
// The count that comes out is the one field.hlsl gives. The tests check this shader against sums done
// on the processor with many more digits than its paths keep.
//
// Compiled once for the square (UC_FORMULA 0) and once for the higher powers (1).

#include "kit/shaders/field_view.hlsli"

#ifndef UC_FORMULA
#define UC_FORMULA 0
#endif

// The same buffer as field.hlsl's (the module fills one), with its spare numbers put to use.
cbuffer Mandelbrot : register(b1) {
    int uIterations;  // how many steps to try before deciding a point is inside
    int uPower;
    int uJulia;
    int uPathLast;  // the last step the table holds
    double2 uC;
    float2 uCF;
    int uAfresh;  // where in the table the path to measure afresh from begins: 0 on the map
    int uSpare3;
};

// The reference path: step s is at column s mod 4096 of row s / 4096, its x and y each as the two
// halves of a double. (A Julia set's two paths are one after the other.)
Texture2D<uint4> uPath : register(t0);

double2 pathAt(int step) {
    uint4 bits = uPath.Load(int3(step & 4095, step >> 12, 0));
    return double2(asdouble(bits.x, bits.y), asdouble(bits.z, bits.w));
}

#if UC_FORMULA == 1
double2 times(double2 a, double2 b) {
    return double2(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x);
}
#endif

float main(float4 position : SV_Position) : SV_Target {
    double2 d0 = fieldPoint(position);  // this pixel's point, measured from the reference point
    double2 d = double2(0.0, 0.0);
    double2 each = d0;              // what is added at every step: the pixel's own share of c
    double2 Z = double2(0.0, 0.0);  // the step of the path z is being measured against (it starts at 0)
    if (uJulia != 0) {
        d = d0;
        each = double2(0.0, 0.0);
        Z = pathAt(0);
    }
    double r2 = 0.0;
    int at = 0;  // which step of the table that is
    int n = 0;
    [loop] for (n = 0; n < uIterations; n++) {
#if UC_FORMULA == 1
        // z^p - Z^p is d times (z^(p-1) + z^(p-2) Z + ... + Z^(p-1)), built up a power at a time.
        double2 was = double2(Z.x + d.x, Z.y + d.y);
        double2 sum = double2(was.x + Z.x, was.y + Z.y);
        double2 Zk = Z;
        [loop] for (int k = 2; k < uPower; k++) {
            Zk = times(Zk, Z);
            sum = times(was, sum);
            sum = double2(sum.x + Zk.x, sum.y + Zk.y);
        }
        d = times(d, sum);
        d = double2(d.x + each.x, d.y + each.y);
#else
        double2 s = double2(2.0 * Z.x + d.x, 2.0 * Z.y + d.y);
        d = double2(s.x * d.x - s.y * d.y + each.x, s.x * d.y + s.y * d.x + each.y);
#endif
        at++;
        Z = pathAt(at);
        double2 z = double2(Z.x + d.x, Z.y + d.y);
        // How big z and d are is judged by their larger part, which costs no multiplying. Only a z
        // that could be out (256 away, so at least 181 one way or the other) has its size worked out.
        double zBig = max(abs(z.x), abs(z.y));
        if (zBig > 181.0) {
            r2 = z.x * z.x + z.y * z.y;
            if (r2 > 65536.0) break;
        }
        // (The path in hand ends where the next begins, or where the table does.)
        int last = at < uAfresh ? uAfresh - 1 : uPathLast;
        if (zBig < max(abs(d.x), abs(d.y)) || at >= last) {
            d = z;
            at = uAfresh;
            Z = double2(0.0, 0.0);
        }
    }
    if (n >= uIterations) return -1.0;

    float smooth = log2(0.5 * log2((float)r2));
#if UC_FORMULA == 1
    smooth /= log2((float)uPower);  // a higher power throws points outwards faster
#endif
    return max(0.0, (float)(n + 1) + 1.0 - smooth);
}
