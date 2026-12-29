// Sandpiles: one round of toppling, worked out for every square at once. This is Sand.h
// (step, pour) over again; the tests hold the two together square for square. A square's
// grains are a whole number kept in a float, which is exact up to 16 million.
cbuffer Table : register(b0) {
    int2 size;  // the table, in squares
    int2 spare;
};

Texture2D<float> cells : register(t0);

static const float kTopplesAt = 4.0, kMostGrains = 10000000.0;

// How many fours a square gives away. (Nothing comes from beyond the table's edge.)
float given(int2 p) {
    if (p.x < 0 || p.y < 0 || p.x >= size.x || p.y >= size.y) return 0.0;
    return floor(cells.Load(int3(p, 0)) / kTopplesAt);
}

// Sets a table going: its start, copied from the one the processor made (or another table).
float4 copyPixel(float4 position : SV_Position) : SV_Target {
    return float4(cells.Load(int3(int2(position.xy), 0)), 0.0, 0.0, 1.0);
}

float4 stepPixel(float4 position : SV_Position) : SV_Target {
    const int2 p = int2(position.xy);
    const float self = cells.Load(int3(p, 0));
    const float kept = self - kTopplesAt * floor(self / kTopplesAt);
    const float got = given(p + int2(0, -1)) + given(p + int2(-1, 0)) + given(p + int2(1, 0)) + given(p + int2(0, 1));
    return float4(min(kept + got, kMostGrains), 0.0, 0.0, 1.0);
}

// A touch of the hand: a round patch, given grains or swept clean.
cbuffer Hand : register(b1) {
    int2 dabAt;      // the middle square
    int dabRadius;
    int dabGrains;   // given to each square; less than 0: swept clean
    int2 dabFrom;    // the middle square of the touch before, in the same drag
    int dabJoined;   // 1 if there was one: the squares it covered get nothing from this touch
    int dabSpare;
};

// (The module sends no touch that cannot reach the table, so these sums stay small.)
bool patchCovers(int2 middle, int2 p) {
    const int2 d = p - middle;
    return d.x * d.x + d.y * d.y <= dabRadius * dabRadius + dabRadius;
}

float4 pourPixel(float4 position : SV_Position) : SV_Target {
    const int2 p = int2(position.xy);
    const float self = cells.Load(int3(p, 0));
    if (!patchCovers(dabAt, p) || (dabJoined != 0 && patchCovers(dabFrom, p))) return float4(self, 0.0, 0.0, 1.0);
    return float4(dabGrains < 0 ? 0.0 : min(self + float(dabGrains), kMostGrains), 0.0, 0.0, 1.0);
}
