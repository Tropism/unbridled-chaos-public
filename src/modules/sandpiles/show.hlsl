// Sandpiles: the picture of a table. Each pixel looks up the squares under it (several places
// within the pixel, so that edges are smooth and squares smaller than a pixel are averaged)
// and gives each its colour from the palette (inkOf in Sand.h). Beyond the table is the floor.
cbuffer Show : register(b0) {
    float2 middle;        // the square under the frame's middle, across and down, with its fraction
    float2 frameSize;
    float cellsPerPixel;
    float offset;         // slides the colours along the palette's loop
    float stretch;        // and spreads them
    int taps;             // places looked at across a pixel (and as many down)
    int2 size;            // the table, in squares
    int2 spare;
};

Texture2D<float> cells : register(t0);
Texture2D palette : register(t1);
SamplerState wrapped : register(s0);

static const float kFloor = 0.35;  // how bright the floor round the table is, against an empty square
static const float kFloorLight = 0.006;  // and a little light of its own, so that a dark table's edge is seen

float4 showPixel(float4 position : SV_Position) : SV_Target {
    float3 sum = float3(0.0, 0.0, 0.0);
    [loop] for (int j = 0; j < taps; ++j) {
        [loop] for (int i = 0; i < taps; ++i) {
            const float2 place = position.xy - 0.5 + (float2(i, j) + 0.5) / float(taps);
            const float2 q = middle + (place - 0.5 * frameSize) * cellsPerPixel;
            const int2 cell = int2(floor(q));
            const bool on = cell.x >= 0 && cell.y >= 0 && cell.x < size.x && cell.y < size.y;
            const float grains = on ? cells.Load(int3(cell, 0)) : 0.0;
            const float ink = grains >= 4.0 ? 0.95 : 0.22 * grains;
            const float3 colour = pow(abs(palette.SampleLevel(wrapped, float2(offset + ink * stretch, 0.5), 0.0).rgb), 2.2);
            sum += on ? colour : colour * kFloor + kFloorLight;
        }
    }
    return float4(pow(saturate(sum / float(taps * taps)), 1.0 / 2.2), 1.0);
}

// For the tests: the grains on the square under each pixel's middle (-1 beyond the table).
float4 fieldPixel(float4 position : SV_Position) : SV_Target {
    const int2 cell = int2(floor(middle + (position.xy - 0.5 * frameSize) * cellsPerPixel));
    const bool on = cell.x >= 0 && cell.y >= 0 && cell.x < size.x && cell.y < size.y;
    return float4(on ? cells.Load(int3(cell, 0)) : -1.0, 0.0, 0.0, 1.0);
}
