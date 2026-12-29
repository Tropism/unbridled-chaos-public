// Circles that are mirrors: for each pixel, how many times its point is mirrored (in the first
// circle, in the order given, that has it on its mirroring side) before no circle mirrors it
// any more. The circles come in the order they are to be tried in (putInOrder in Mirrors.h). The value is
// the first mirror's number * 4096 + that count, or -1 if it is still being mirrored when the
// goes run out. The same sums as fieldValue in Mirrors.h; the tests check that the two agree.

#include "kit/shaders/field_view.hlsli"

cbuffer Mirrors : register(b1) {
    float4 uCircles[8];  // each: x, y, radius, and its own number, plus a half if it mirrors what is outside it
    int uCount;          // how many of them there are
    int uGoes;           // how many mirrorings to follow
    int uMirrorSpare0;
    int uMirrorSpare1;
};

static const float kGroup = 4096.0;

float main(float4 position : SV_Position) : SV_Target {
    real2 p = fieldPoint(position);
    real x = p.x, y = p.y;
    int first = 0;
    [loop] for (int n = 0; n <= uGoes; n++) {
        int hit = -1;
        real hitX = 0.0, hitY = 0.0, hitD2 = 0.0, hitR2 = 0.0;
        [loop] for (int k = 0; k < uCount; k++) {
            real dx = x - (real)uCircles[k].x, dy = y - (real)uCircles[k].y;
            real d2 = dx * dx + dy * dy, r2 = (real)uCircles[k].z * (real)uCircles[k].z;
            bool mirrors = frac(uCircles[k].w) > 0.25 ? d2 > r2 : d2 < r2;
            if (mirrors && hit < 0) {
                hit = k;
                hitX = dx;
                hitY = dy;
                hitD2 = d2;
                hitR2 = r2;
            }
        }
        if (hit < 0) return (float)first * kGroup + (float)n;
        if (n == uGoes) break;
        if (n == 0) first = (int)uCircles[hit].w;
        if (!(hitD2 > 0.0)) return -1.0;
        x = (real)uCircles[hit].x + hitR2 * hitX / hitD2;
        y = (real)uCircles[hit].y + hitR2 * hitY / hitD2;
    }
    return -1.0;
}
