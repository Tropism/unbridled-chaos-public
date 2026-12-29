// Reaction and diffusion: the picture of a world. Each pixel is coloured by how much V there is
// under it (smoothly between cells), and lit a little from one side as if V were height.
cbuffer Show : register(b0) {
    int2 middleCell;      // the cell under the frame's middle
    float2 middleWithin;  // and where in that cell the middle is, 0 to 1 across and down
    float2 frameSize;
    float cellsPerPixel;
    float offset;         // slides the colours along the palette's loop
    float stretch;        // and spreads them
    float relief;         // how strongly it is lit from the side (0: flat)
    int2 size;            // the world, in cells
    int taps;             // places looked at across a pixel (and as many down)
    int3 spare;
};

Texture2D<float2> cells : register(t0);
Texture2D palette : register(t1);
SamplerState wrapped : register(s0);

static const float kFullV = 0.36, kFullInk = 0.72;

// The cell at a place counted in cells from the cell under the frame's middle, round the
// world's edges. (How many worlds along is worked out in floats, which may be one out at an
// edge; the rest is in whole numbers, and puts that right.)
int2 inWorld(int2 fromMiddle) {
    const int2 cell = middleCell + fromMiddle;
    int2 inside = cell - size * int2(floor(float2(cell) / float2(size)));
    if (inside.x < 0) inside.x += size.x;
    if (inside.x >= size.x) inside.x -= size.x;
    if (inside.y < 0) inside.y += size.y;
    if (inside.y >= size.y) inside.y -= size.y;
    return clamp(inside, int2(0, 0), size - 1);
}

// V at a place of the frame, mixed from the four cells whose middles are round it.
float amountAt(float2 pixel) {
    const float2 q = middleWithin + (pixel - 0.5 * frameSize) * cellsPerPixel - 0.5;
    const float2 whole = floor(q), part = q - whole;
    const int2 corner = int2(whole);
    const float a = cells.Load(int3(inWorld(corner), 0)).y, b = cells.Load(int3(inWorld(corner + int2(1, 0)), 0)).y;
    const float c = cells.Load(int3(inWorld(corner + int2(0, 1)), 0)).y, d = cells.Load(int3(inWorld(corner + int2(1, 1)), 0)).y;
    return lerp(lerp(a, b, part.x), lerp(c, d, part.x), part.y);
}

float4 showPixel(float4 position : SV_Position) : SV_Target {
    float3 sum = float3(0.0, 0.0, 0.0);
    // A cell's breadth in pixels, for measuring the slope across: from one cell to the next but
    // one, however many pixels that is, so that a poster shows the relief the window did.
    const float reach = 1.0 / cellsPerPixel;
    [loop] for (int j = 0; j < taps; ++j) {
        [loop] for (int i = 0; i < taps; ++i) {
            const float2 place = position.xy - 0.5 + (float2(i, j) + 0.5) / float(taps);
            const float amount = amountAt(place);
            const float ink = kFullInk * saturate(amount / kFullV);
            float3 colour = pow(abs(palette.SampleLevel(wrapped, float2(offset + ink * stretch, 0.5), 0.0).rgb), 2.2);
            if (relief > 0.0) {
                // Lit from the top left, with V as height: brighter on the slopes that face the
                // light, where the ground rises going away from it.
                const float rise = (amountAt(place + float2(reach, reach)) - amountAt(place + float2(-reach, -reach))) / kFullV;
                colour *= max(1.0 + relief * 1.6 * rise, 0.0);
            }
            sum += colour;
        }
    }
    return float4(pow(saturate(sum / float(taps * taps)), 1.0 / 2.2), 1.0);
}

// For the tests: how much V is in the cell under each pixel's middle (and U beside it).
float4 fieldPixel(float4 position : SV_Position) : SV_Target {
    const float2 q = middleWithin + (position.xy - 0.5 * frameSize) * cellsPerPixel;
    return float4(cells.Load(int3(inWorld(int2(floor(q))), 0)).yx, 0.0, 1.0);
}
