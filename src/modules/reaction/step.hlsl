// Reaction and diffusion: one step of a world, worked out for every cell at once. This is
// Chemistry.h (nextCell, cover) over again, in the same order; the tests hold the two together.
cbuffer Recipe : register(b0) {
    int2 size;   // the world, in cells
    float feed;  // how fast U is put back
    float kill;  // how fast V is taken away
};

Texture2D<float2> cells : register(t0);

static const float kSpreadU = 1.0, kSpreadV = 0.5, kSideWeight = 0.2, kCornerWeight = 0.05;
static const float kDrawnU = 0.5, kDrawnV = 0.25;

// (The edges join up.)
float2 cellAt(int2 p) {
    return cells.Load(int3(int2(uint2(p + size) % uint2(size)), 0));
}

// Sets a world going: its start, copied from the table the processor made (or another world).
float4 copyPixel(float4 position : SV_Position) : SV_Target {
    return float4(cells.Load(int3(int2(position.xy), 0)), 0.0, 1.0);
}

float4 stepPixel(float4 position : SV_Position) : SV_Target {
    const int2 p = int2(position.xy);
    const float2 self = cellAt(p);
    const float2 sides = ((cellAt(p + int2(0, -1)) + cellAt(p + int2(-1, 0))) + cellAt(p + int2(1, 0))) + cellAt(p + int2(0, 1));
    const float2 corners =
        ((cellAt(p + int2(-1, -1)) + cellAt(p + int2(1, -1))) + cellAt(p + int2(-1, 1))) + cellAt(p + int2(1, 1));
    const float2 spread = kSideWeight * sides + kCornerWeight * corners - self;
    const float react = self.x * self.y * self.y;
    const float u = self.x + (kSpreadU * spread.x - react + feed * (1.0 - self.x));
    const float v = self.y + (kSpreadV * spread.y + react - (feed + kill) * self.y);
    return float4(saturate(u), saturate(v), 0.0, 1.0);
}

// A touch of the brush: a short line with a soft edge.
cbuffer Brush : register(b1) {
    float2 dabMiddle;  // the line's middle, in cells
    float2 dabHalf;    // from its middle to one end
    float dabRadius;
    float dabRubbing;  // 1: rubbing out
    float2 dabSpare;
};

float4 paintPixel(float4 position : SV_Position) : SV_Target {
    const int2 p = int2(position.xy);
    const float2 self = cells.Load(int3(p, 0));
    float2 d = (float2(p) + 0.5) - dabMiddle;
    d -= float2(size) * round(d / float2(size));
    const float length2 = dot(dabHalf, dabHalf);
    const float along = length2 > 0.0 ? clamp(dot(d, dabHalf) / length2, -1.0, 1.0) : 0.0;
    const float share = saturate(dabRadius + 0.5 - length(d - along * dabHalf));
    const float2 to = dabRubbing > 0.5 ? float2(1.0, 0.0) : float2(kDrawnU, kDrawnV);
    return float4(self + (to - self) * share, 0.0, 1.0);
}
