// Toy universes: one generation of a world, worked out for every cell at once. This is Rules.h
// (nextCell) over again; the tests hold the two to the same answer, cell for cell.
cbuffer Rule : register(b0) {
    int2 size;     // the world, in cells
    uint family;   // 0 Life and its kin, 1 cyclic, 2 excitable
    uint birth;    // Life: bit n set, a dead cell with n live neighbours is born
    uint survive;  // Life: bit n set, a live cell with n live neighbours lives on
    uint brain;    // Brian's Brain: live cells always die, and take a generation over it
    int glow;      // Life: for how many generations a dead cell glows
    int states;    // cyclic: how many colours
    int threshold; // cyclic: how many neighbours of the next colour it takes
    uint eight;    // cyclic, excitable: eight neighbours, not four
    int recovery;  // excitable: how many generations a cell takes to recover
    uint spare;
};

Texture2D<uint> cells : register(t0);

static const int kAlive = 255, kDying = 254, kGlow = 253;
static const int kResting = 0, kExcited = 1, kRecovering = 2;

// (The edges join up.)
int cellAt(int2 p) {
    return int(cells.Load(int3(uint2(p + size) % uint2(size), 0)));
}

// Sets a world going: its start, copied from the table the processor made.
uint copyPixel(float4 position : SV_Position) : SV_Target {
    return cells.Load(int3(position.xy, 0));
}

// A touch of the brush (Rules.h, `covers`, over again): the cells within reach of a short line
// take one number, and the rest are copied as they are. Whole numbers throughout.
cbuffer Brush : register(b1) {
    int2 dabFrom;   // the cell the line starts in
    int2 dabAlong;  // from there to the cell it ends in
    int dabRadius;
    int dabValue;
    int2 dabSpare;
};

uint paintPixel(float4 position : SV_Position) : SV_Target {
    const int2 p = int2(position.xy);
    // From the line's start to this cell, the short way round the world.
    const int2 middle = int2(uint2(size) >> 1U);
    const int2 d = int2(uint2(p - dabFrom + size + middle) % uint2(size)) - middle;
    const int reach = dabRadius * dabRadius + dabRadius;
    const int along = d.x * dabAlong.x + d.y * dabAlong.y, length2 = dabAlong.x * dabAlong.x + dabAlong.y * dabAlong.y;
    bool under;
    if (length2 == 0 || along <= 0) {
        under = d.x * d.x + d.y * d.y <= reach;
    } else if (along >= length2) {
        const int2 e = d - dabAlong;
        under = e.x * e.x + e.y * e.y <= reach;
    } else {
        const int across = d.x * dabAlong.y - d.y * dabAlong.x, breadth = 2 * dabRadius + 1;
        // (Not past 32 cells for each of the brush's: the longest dab. `across` squared would
        // not fit a whole number for a cell far to the side in the biggest world.)
        under = abs(across) <= breadth * 32 && 4 * across * across <= breadth * breadth * length2;
    }
    return under ? uint(dabValue) : cells.Load(int3(p, 0));
}

uint stepPixel(float4 position : SV_Position) : SV_Target {
    const int2 p = int2(position.xy);
    const int self = cellAt(p);
    // The four that share a side with the cell first, then the four at its corners.
    const int around[8] = {cellAt(p + int2(0, -1)),  cellAt(p + int2(-1, 0)), cellAt(p + int2(1, 0)),  cellAt(p + int2(0, 1)),
                           cellAt(p + int2(-1, -1)), cellAt(p + int2(1, -1)), cellAt(p + int2(-1, 1)), cellAt(p + int2(1, 1))};
    if (family == 0U) {
        int alive = 0;
        for (int i = 0; i < 8; ++i) alive += around[i] == kAlive ? 1 : 0;
        if (self == kAlive) {
            if (brain != 0U) return uint(kDying);
            return ((survive >> uint(alive)) & 1U) != 0U ? uint(kAlive) : uint(clamp(glow, 0, kGlow));
        }
        if (self == kDying) return uint(clamp(glow, 0, kGlow));
        return ((birth >> uint(alive)) & 1U) != 0U ? uint(kAlive) : uint(max(self - 1, 0));
    }
    const int count = eight != 0U ? 8 : 4;
    if (family == 1U) {
        const int next = int(uint(self + 1) % uint(states));
        int ahead = 0;
        for (int i = 0; i < count; ++i) ahead += around[i] == next ? 1 : 0;
        return uint(ahead >= threshold ? next : self);
    }
    if (self == kExcited) return uint(kRecovering);
    if (self >= kRecovering) return uint(self - kRecovering + 1 >= recovery ? kResting : self + 1);
    bool woken = false;
    for (int i = 0; i < count; ++i) woken = woken || around[i] == kExcited;
    return woken ? uint(kExcited) : uint(kResting);
}
