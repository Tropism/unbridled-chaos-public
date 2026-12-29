// One go of the chaos game for every point (for kit/CountCanvas, which keeps the points and counts
// them into the picture): each throws its own dice, picks one of the game's moves, and makes it.
//
// The same sums as Games.h, which the tests compare this with. Only the dice differ: here each point
// gets a well-mixed number from its place in the square and the number of the go.
#include "kit/shaders/count_step.hlsli"

#define MOST_MOVES 24

cbuffer Rule : register(b0) {
    float4 turns[MOST_MOVES];   // each move's a, b, c, d: the point (x, y) goes to (a x + b y + e, c x + d y + f)
    float4 shifts[MOST_MOVES];  // its e and f, and its chance
    uint moves;                 // how many there are
    uint corners;               // the first so many are jumps towards the corners of a polygon...
    uint barred;                // ...and bit k bars a jump towards the corner k places round from the last one
    uint blend;                 // the number the picture is coloured by: 0, the last move; 1, the last few, the latest counting most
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

bool mayFollow(int last, int next) {
    if (last < 0 || last >= (int)corners || next >= (int)corners) return true;
    const uint round = (uint)(next - last + (int)corners) % corners;
    return ((barred >> round) & 1u) == 0u;
}

float4 main(float4 position : SV_Position) : SV_Target {
    const uint2 at = uint2(position.xy);
    const uint index = at.y * side + at.x;
    if (seeding != 0) {
        // Close to the middle, each at a place of its own. (Where they start does not matter: every
        // move brings any two points nearer, so all of them are soon on the picture.)
        const float2 p = (float2(mixed(index * 2u + 1u) >> 8, mixed(index * 2u + 2u) >> 8) * (1.0 / 16777216.0) - 0.5) * 0.1;
        return float4(p, 0.0, -1.0);  // no move made yet
    }
    const float4 was = before.Load(int3(at, 0));
    const int last = (int)was.w;
    const float thrown = float(mixed(index ^ mixed(turn * 0x9e3779b9U + 0x85ebca6bU)) >> 8) * (1.0 / 16777216.0);

    float total = 0.0;
    for (uint i = 0; i < moves; ++i)
        if (mayFollow(last, (int)i)) total += shifts[i].z;
    const float wanted = thrown * total;
    float sofar = 0.0;
    int chosen = last >= 0 ? last : 0;
    for (uint j = 0; j < moves; ++j) {
        if (!mayFollow(last, (int)j)) continue;
        chosen = (int)j;
        sofar += shifts[j].z;
        if (wanted < sofar) break;
    }

    const float4 t = turns[chosen];
    const float2 q = float2(t.x * was.x + t.y * was.y + shifts[chosen].x, t.z * was.x + t.w * was.y + shifts[chosen].y);
    const float tag = blend != 0 ? 0.5 * (was.z + (float)chosen) : (float)chosen;
    return float4(q, tag, (float)chosen);
}
