// Frost: the picture of a pane. Each pixel looks up the squares under it (several places
// within the pixel, so that edges are smooth and squares smaller than a pixel are averaged).
// Ice is coloured from the palette by when it froze, so that the frost shows its rings as a
// tree does; the glass is the palette's start, darkened, and a speck is a faint light on it.
cbuffer Show : register(b0) {
    float2 middle;        // the square under the frame's middle, across and down, with its fraction
    float2 frameSize;
    float cellsPerPixel;
    float offset;         // slides the colours along the palette's loop
    float stretch;        // and spreads them
    int taps;             // places looked at across a pixel (and as many down)
    int2 size;            // the pane, in squares
    float2 showSpare;
};

Texture2D<float> cells : register(t0);
Texture2D palette : register(t1);
SamplerState wrapped : register(s0);

static const float kIce = 2.0;
static const float kGlass = 0.07;       // how bright the glass is, against the palette's start
static const float kSpeck = 0.3;        // the light of a speck
static const float kBeyond = 0.4;       // how bright it is beyond the pane, against the glass
static const float kBeyondLight = 0.004;
// Where on the palette ice is: the first at kFirstInk, later ice further along, quickly at
// first and never past kLastInk (so that it does not come round to the glass's colour).
static const float kFirstInk = 0.3, kLastInk = 0.72;
static const float kRingSteps = 60.0;  // the square root of the steps that takes it most of the way

float3 inked(float ink) {
    return pow(abs(palette.SampleLevel(wrapped, float2(offset + ink * stretch, 0.5), 0.0).rgb), 2.2);
}

float4 showPixel(float4 position : SV_Position) : SV_Target {
    const float3 glass = inked(0.0) * kGlass;
    const float3 speck = glass + inked(kFirstInk) * kSpeck;
    float3 sum = float3(0.0, 0.0, 0.0);
    [loop] for (int j = 0; j < taps; ++j) {
        [loop] for (int i = 0; i < taps; ++i) {
            const float2 place = position.xy - 0.5 + (float2(i, j) + 0.5) / float(taps);
            const float2 q = middle + (place - 0.5 * frameSize) * cellsPerPixel;
            const int2 cell = int2(floor(q));
            const bool on = cell.x >= 0 && cell.y >= 0 && cell.x < size.x && cell.y < size.y;
            const float held = on ? cells.Load(int3(cell, 0)) : 0.0;
            float3 colour = glass;
            if (held >= kIce)
                colour = inked(kFirstInk + (kLastInk - kFirstInk) * (1.0 - exp(-sqrt(held - kIce) / kRingSteps)));
            else if (held >= 1.0)
                colour = speck;
            sum += on ? colour : colour * kBeyond + kBeyondLight;
        }
    }
    return float4(pow(saturate(sum / float(taps * taps)), 1.0 / 2.2), 1.0);
}

// For the tests: the number of the square under each pixel's middle (-1 beyond the pane).
float4 fieldPixel(float4 position : SV_Position) : SV_Target {
    const int2 cell = int2(floor(middle + (position.xy - 0.5 * frameSize) * cellsPerPixel));
    const bool on = cell.x >= 0 && cell.y >= 0 && cell.x < size.x && cell.y < size.y;
    return float4(on ? cells.Load(int3(cell, 0)) : -1.0, 0.0, 0.0, 1.0);
}
