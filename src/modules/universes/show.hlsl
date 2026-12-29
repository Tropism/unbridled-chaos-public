// Toy universes: the picture of a world. Each pixel looks up the cells under it (several places
// within the pixel, so that cell edges are smooth and cells smaller than a pixel are averaged)
// and gives each its colour from the palette (inkOf in Rules.h).
cbuffer Show : register(b0) {
    int2 middleCell;      // the cell under the frame's middle
    float2 middleWithin;  // and where in that cell the middle is, 0 to 1 across and down
    float2 frameSize;
    float cellsPerPixel;
    float offset;         // slides the colours along the palette's loop
    float stretch;        // and spreads them
    uint family;          // 0 Life and its kin, 1 cyclic, 2 excitable
    int states;           // cyclic: how many colours
    int taps;             // places looked at across a pixel (and as many down)
    int2 size;            // the world, in cells
    float gridLine;       // how strongly the lines between cells are drawn (0: not at all)
    int recovery;         // excitable: how many generations a cell takes to recover
    int glow;             // Life: for how many generations a dead cell glows
    int3 spare;
};

Texture2D<uint> cells : register(t0);
Texture2D palette : register(t1);
SamplerState wrapped : register(s0);

static const int kAlive = 255, kDying = 254, kGlow = 253;
static const int kExcited = 1, kRecovering = 2;
static const float kOnInk = 0.6, kBetweenInk = 0.35, kGlowInk = 0.3;

// Where on the palette's loop a cell's colour is.
float inkOf(int cell) {
    if (family == 0U) {
        if (cell == kAlive) return kOnInk;
        if (cell == kDying) return kBetweenInk;
        return glow > 0 ? kGlowInk * float(min(cell, glow)) / float(glow) : 0.0;
    }
    if (family == 1U) return float(uint(cell) % uint(states)) / float(states);
    if (cell == kExcited) return kOnInk;
    if (cell < kRecovering) return 0.0;
    return kBetweenInk * max(1.0 - float(cell - kRecovering) / float(recovery), 0.0);
}

// Which cell is at a place of the frame, and where in the cell that is.
int2 cellUnder(float2 pixel, out float2 within) {
    const float2 q = middleWithin + (pixel - 0.5 * frameSize) * cellsPerPixel;
    const float2 whole = floor(q);
    within = q - whole;
    // Round the world's edges. How many worlds along is worked out in floats, which may be one
    // out at an edge; the rest is in whole numbers, and puts that right.
    const int2 cell = middleCell + int2(whole);
    int2 inside = cell - size * int2(floor(float2(cell) / float2(size)));
    if (inside.x < 0) inside.x += size.x;
    if (inside.x >= size.x) inside.x -= size.x;
    if (inside.y < 0) inside.y += size.y;
    if (inside.y >= size.y) inside.y -= size.y;
    return clamp(inside, int2(0, 0), size - 1);
}

float4 showPixel(float4 position : SV_Position) : SV_Target {
    float3 sum = float3(0.0, 0.0, 0.0);
    [loop] for (int j = 0; j < taps; ++j) {
        [loop] for (int i = 0; i < taps; ++i) {
            const float2 place = position.xy - 0.5 + (float2(i, j) + 0.5) / float(taps);
            float2 within;
            const int2 cell = cellUnder(place, within);
            const float ink = inkOf(int(cells.Load(int3(cell, 0))));
            const float3 colour = pow(abs(palette.SampleLevel(wrapped, float2(offset + ink * stretch, 0.5), 0.0).rgb), 2.2);
            // A thin dark line between cells, once they are big enough to be told apart.
            const float edge = min(min(within.x, 1.0 - within.x), min(within.y, 1.0 - within.y));
            sum += colour * (edge < 0.5 * cellsPerPixel ? 1.0 - gridLine : 1.0);
        }
    }
    return float4(pow(saturate(sum / float(taps * taps)), 1.0 / 2.2), 1.0);
}

// For the tests: the number in the cell under each pixel's middle.
float4 fieldPixel(float4 position : SV_Position) : SV_Target {
    float2 within;
    return float4(float(cells.Load(int3(cellUnder(position.xy, within), 0))), 0.0, 0.0, 1.0);
}
