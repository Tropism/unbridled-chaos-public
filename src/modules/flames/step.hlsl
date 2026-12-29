// One go of a fractal flame for every point (for kit/CountCanvas, which keeps the points and counts
// them into the picture): each throws its own dice, picks one of the flame's moves, makes it, bends
// where that took it, and has its colour pulled towards the move's.
//
// The same sums as Flame.h, which the tests compare this with. Only the dice differ: here each
// point gets well-mixed numbers from its place in the square and the number of the go.
#include "kit/shaders/count_step.hlsli"

#define MOST_MOVES 5

cbuffer Rule : register(b0) {
    float4 turns[MOST_MOVES];   // each move's a, b, c, d: the point (x, y) goes to (a x + b y + e, c x + d y + f)
    float4 shifts[MOST_MOVES];  // its e and f, its chance, and the colour it pulls towards
    float4 bends[MOST_MOVES];   // the two ways it is bent (whole numbers), and how much of the second
    float bend;                 // how much of the bend is used
    uint symmetry;              // the point is turned by a random number of this many shares of once round
    uint mirrored;              // 1: and is, or is not, put across the y axis
    uint spare;
};

static const float kPi = 3.14159265358979;
static const float kTiny = 1e-10;
static const float kFarthest = 1e10;

// A well-mixed whole number from a counter.
uint mixed(uint n) {
    n ^= n >> 16;
    n *= 0x7feb352dU;
    n ^= n >> 15;
    n *= 0x846ca68bU;
    n ^= n >> 16;
    return n;
}

// Where the bend `kind` takes a point: vary() in Flame.h.
float2 varied(uint kind, float2 p, bool coin) {
    const float x = p.x, y = p.y;
    const float r2 = dot(p, p), r = sqrt(r2), theta = atan2(x, y);
    [branch] switch (kind) {
    case 1:
        return float2(sin(x), sin(y));
    case 2:
        return p / (r2 + kTiny);
    case 3:
        return float2(x * sin(r2) - y * cos(r2), x * cos(r2) + y * sin(r2));
    case 4:
        return float2((x - y) * (x + y), 2.0 * x * y) / (r + kTiny);
    case 5:
        return float2(theta / kPi, r - 1.0);
    case 6:
        return r * float2(sin(theta + r), cos(theta - r));
    case 7:
        return r * float2(sin(theta * r), -cos(theta * r));
    case 8:
        return theta / kPi * float2(sin(kPi * r), cos(kPi * r));
    case 9:
        return float2(cos(theta) + sin(r), sin(theta) - cos(r)) / (r + kTiny);
    case 10:
        return float2(sin(theta) / (r + kTiny), cos(theta) * (r + kTiny));
    case 11:
        return float2(sin(theta) * cos(r), cos(theta) * sin(r));
    case 12: {
        const float n0 = sin(theta + r), n1 = cos(theta - r);
        const float m0 = n0 * n0 * n0 * r, m1 = n1 * n1 * n1 * r;
        return float2(m0 + m1, m0 - m1);
    }
    case 13: {
        const float a = 0.5 * theta + (coin ? kPi : 0.0);
        return sqrt(r) * float2(cos(a), sin(a));
    }
    case 14:
        return float2(x < 0.0 ? 2.0 * x : x, y < 0.0 ? 0.5 * y : y);
    case 15:
        return 2.0 / (r + 1.0) * float2(y, x);
    case 16:
        return exp(x - 1.0) * float2(cos(kPi * y), sin(kPi * y));
    case 17:
        return float2(cos(kPi * x) * cosh(y), -sin(kPi * x) * sinh(y));
    case 18:
        return 2.0 / (r + 1.0) * p;
    case 19:
        return p / (0.25 * r2 + 1.0);
    case 20:
        return float2(sin(x), y);
    case 21:
        return float2(sin(x) / cos(y), tan(y));
    case 22: {
        const float s = x * x - y * y;
        return p * sqrt(1.0 / (s * s + kTiny));
    }
    default:
        return p;
    }
}

float4 main(float4 position : SV_Position) : SV_Target {
    const uint2 at = uint2(position.xy);
    const uint index = at.y * side + at.x;
    // Three well-mixed numbers for this point and this go, each made from the one before.
    const uint first = mixed(index ^ mixed(turn * 0x9e3779b9U + 0x85ebca6bU));
    const uint second = mixed(first ^ 0x68bc21ebU);
    const uint third = mixed(second ^ 0x02e5be93U);
    // Somewhere in the square from -1 to 1 each way: where a point starts, and where one that has
    // flown off is put back.
    const float2 afresh = float2(second >> 8, third >> 8) * (2.0 / 16777216.0) - 1.0;
    if (seeding != 0) return float4(afresh, float(first >> 8) * (1.0 / 16777216.0), 0.0);

    const float4 was = before.Load(int3(at, 0));
    const float thrown = float(first >> 8) * (1.0 / 16777216.0);
    float total = 0.0;
    for (uint i = 0; i < MOST_MOVES; ++i) total += shifts[i].z;
    const float wanted = thrown * total;
    float sofar = 0.0;
    uint chosen = 0;
    for (uint j = 0; j < MOST_MOVES; ++j) {
        if (!(shifts[j].z > 0.0)) continue;
        chosen = j;
        sofar += shifts[j].z;
        if (wanted < sofar) break;
    }

    // A flame with no moves in it draws nothing: its points are kept far from any picture.
    if (!(total > 0.0)) return float4(-1e9, -1e9, was.z, 0.0);

    const float4 t = turns[chosen];
    const float2 plain = float2(t.x * was.x + t.y * was.y + shifts[chosen].x, t.z * was.x + t.w * was.y + shifts[chosen].y);
    const bool coin = (second & 1u) != 0u;
    const float2 one = varied((uint)bends[chosen].x, plain, coin);
    const float2 other = varied((uint)bends[chosen].y, plain, coin);
    float2 q = lerp(plain, lerp(one, other, bends[chosen].z), bend);
    const float colour = 0.5 * (was.z + shifts[chosen].w);

    if (symmetry > 1u) {
        const uint shares = (second >> 8) % symmetry;
        if (shares != 0u) {
            const float angle = 2.0 * kPi * float(shares) / float(symmetry);
            const float cosine = cos(angle), sine = sin(angle);
            q = float2(q.x * cosine - q.y * sine, q.x * sine + q.y * cosine);
        }
    }
    if (mirrored != 0u && (second & 2u) != 0u) q.x = -q.x;

    // A point that has flown off (or is no number at all) is put back. (min and max give the other
    // number when one is not a number, so what comes of them can always be compared.)
    const float2 held = min(max(q, -kFarthest), kFarthest);
    if (abs(held.x) >= kFarthest || abs(held.y) >= kFarthest) return float4(afresh, colour, (float)chosen);
    return float4(held, colour, (float)chosen);
}
