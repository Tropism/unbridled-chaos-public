// Frost: one step of wandering and freezing, worked out for every square at once. This is
// Frost.h (step, plant) over again; the tests hold the two together square for square. A
// square's number is a whole number kept in a float, which is exact up to 16 million.
cbuffer Pane : register(b0) {
    int2 size;     // the pane, in squares
    uint uRound;   // the round the step starts from
    uint seed;     // the dice
    uint sticks;   // the chance that a speck touching ice freezes, in parts of 16777216
    uint3 paneSpare;
};

Texture2D<float> cells : register(t0);

static const float kLoose = 1.0, kIce = 2.0, kLatest = 10000000.0;
static const uint kTurnSalt = 0x1f83d9abu, kStickSalt = 0x5be0cd19u;

// A well-mixed whole number from one.
uint mixed(uint n) {
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    n ^= n >> 16;
    return n;
}

// The dice for a square (or a block, by its top left square) at this step.
uint thrown(uint salt, int2 p) {
    uint n = mixed((seed + salt) * 0x9e3779b9u + uRound);
    n = mixed(n ^ ((uint)p.x * 0x85ebca6bu));
    return mixed(n ^ ((uint)p.y * 0xc2b2ae35u));
}

float cellAt(int2 p) {
    return cells.Load(int3(p, 0));
}
bool iceAt(int2 p) {
    return p.x >= 0 && p.y >= 0 && p.x < size.x && p.y < size.y && cells.Load(int3(p, 0)) >= kIce;
}

// Sets a pane going: its start, copied from the one the processor made (or another pane).
float4 copyPixel(float4 position : SV_Position) : SV_Target {
    return float4(cells.Load(int3(int2(position.xy), 0)), 0.0, 0.0, 1.0);
}

float4 stepPixel(float4 position : SV_Position) : SV_Target {
    const int2 p = int2(position.xy);
    float cell = cellAt(p);
    // The square's block, and where in it the square is. (Half blocks at the edges stay.)
    const int shift = (int)(uRound & 1u);
    const int2 spot = (p + shift) & 1;
    const int2 corner = p - spot;
    if (corner.x >= 0 && corner.y >= 0 && corner.x + 1 < size.x && corner.y + 1 < size.y) {
        const bool held = cellAt(corner) >= kIce || cellAt(corner + int2(1, 0)) >= kIce || cellAt(corner + int2(0, 1)) >= kIce ||
                          cellAt(corner + int2(1, 1)) >= kIce;
        if (!held) {
            // Turned clockwise, or the other way: what comes to this square.
            const bool clockwise = ((thrown(kTurnSalt, corner) >> 16) & 1u) != 0u;
            const int2 source = clockwise ? int2(spot.y, 1 - spot.x) : int2(1 - spot.y, spot.x);
            cell = cellAt(corner + source);
        }
    }
    if (cell == kLoose) {
        const bool touching = iceAt(p + int2(-1, -1)) || iceAt(p + int2(0, -1)) || iceAt(p + int2(1, -1)) || iceAt(p + int2(-1, 0)) ||
                              iceAt(p + int2(1, 0)) || iceAt(p + int2(-1, 1)) || iceAt(p + int2(0, 1)) || iceAt(p + int2(1, 1));
        if (touching && (thrown(kStickSalt, p) >> 8) < sticks) cell = kIce + min(float(uRound) + 1.0, kLatest);
    }
    return float4(cell, 0.0, 0.0, 1.0);
}

// A touch of the hand: a round patch, made ice or melted.
cbuffer Hand : register(b1) {
    int2 dabAt;      // the middle square
    int dabRadius;
    int dabMelts;    // not 0: ice is taken away, in place of made
    uint dabRound;   // the round the pane is at: what the new ice tells of
    uint3 dabSpare;
};

// (The module sends no touch that cannot reach the pane, so these sums stay small.)
float4 plantPixel(float4 position : SV_Position) : SV_Target {
    const int2 p = int2(position.xy);
    const float self = cells.Load(int3(p, 0));
    const int2 d = p - dabAt;
    if (d.x * d.x + d.y * d.y > dabRadius * dabRadius + dabRadius) return float4(self, 0.0, 0.0, 1.0);
    if (dabMelts != 0) return float4(self >= kIce ? 0.0 : self, 0.0, 0.0, 1.0);
    return float4(self >= kIce ? self : kIce + min(float(dabRound), kLatest), 0.0, 0.0, 1.0);
}
