// Moves every point on by one go of the map (for kit/CountCanvas, which keeps the points and counts
// them into the picture). The first time, each is put at a place of its own, all of them close to the place Maps.h starts its one point from: so they are a million
// copies of very nearly that one point, which chaos then spreads all over its attractor, and not
// points from all over the plane, some of which might be drawn to a different attractor altogether.
//
// The four maps here are the same sums as Maps.h, which the tests compare this with.
#include "kit/shaders/count_step.hlsli"

cbuffer Rule : register(b0) {
    float4 numbers;  // a, b, c, d
    uint map;
    uint spare0;
    uint spare1;
    uint spare2;
};

// A well-mixed whole number from a counter.
uint mixed(uint n) {
    n ^= n >> 16;
    n *= 0x7feb352dU;
    n ^= n >> 15;
    n *= 0x846ca68bU;
    n ^= n >> 16;
    return n;
}

float2 applied(float2 p) {
    const float a = numbers.x, b = numbers.y, c = numbers.z, d = numbers.w;
    if (map == 1)  // De Jong
        return float2(sin(a * p.y) - cos(b * p.x), sin(c * p.x) - cos(d * p.y));
    if (map == 2)  // Svensson
        return float2(d * sin(a * p.x) - sin(b * p.y), c * cos(a * p.x) + cos(b * p.y));
    if (map == 3)  // Fractal Dream
        return float2(sin(p.y * b) + c * sin(p.x * b), sin(p.x * a) + d * sin(p.y * a));
    return float2(sin(a * p.y) + c * cos(a * p.x), sin(b * p.x) + d * cos(b * p.y));  // Clifford
}

float4 main(float4 position : SV_Position) : SV_Target {
    const uint2 at = uint2(position.xy);
    if (seeding != 0) {
        const uint n = (at.y * 4096u + at.x) * 2u;
        const float2 p = 0.1 + (float2(mixed(n + 1u) >> 8, mixed(n + 2u) >> 8) * (1.0 / 16777216.0) - 0.5) * 0.1;  // within 0.05 of (0.1, 0.1)
        return float4(p, 0.0, 0.0);
    }
    const float2 p = before.Load(int3(at, 0)).xy;
    const float2 q = applied(p);
    return float4(q, length(q - p), 0.0);
}
