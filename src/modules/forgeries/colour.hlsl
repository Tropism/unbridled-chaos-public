// Colours for the fractal forgeries. land.hlsl has said, for each pixel, what is seen there, its tone
// (its height above the sea, halved), how much light reaches it and how much shine it has; here that
// becomes a colour from the palette. A change of colours shows at once by repeating only this.
//
// Several samples, each a little off the pixel's middle, are added up (addPixel) and their average
// shown (showPixel): that is what smooths the edges.
cbuffer Colour : register(b0) {
    float offset;      // slides the colours along the palette's loop
    float stretch;     // and spreads them
    float smoothness;  // 1: tones blend. 0: each band of height one flat colour, as on a contour map
    float samples;     // showPixel: how many have been added up
    float3 backTop;    // the backdrop's colours, as light
    float cropTop;     // the part of the whole picture this frame is, down from the top
    float3 backBottom;
    float cropHeight;
    float2 frameSize;
    float2 spare;
};

Texture2D<float4> seen : register(t0);
Texture2D palette : register(t1);
Texture2D<float4> added : register(t0);
SamplerState wrapped : register(s0);

static const float kBands = 48.0;  // to the whole palette

float4 wholeVertex(uint id : SV_VertexID) : SV_Position {
    return float4(float((id << 1) & 2U) * 2.0 - 1.0, 1.0 - float(id & 2U) * 2.0, 0.0, 1.0);
}

// The palette's colour for a tone, as light (paletteAt of Heights.h).
float3 inkFor(float tone) {
    const float banded = (floor(tone * stretch * kBands) + 0.5) / kBands;
    const float at = clamp(lerp(banded, tone * stretch, smoothness), -0.49, 0.49);
    return pow(abs(palette.SampleLevel(wrapped, float2(offset + at, 0.5), 0.0).rgb), 2.2);
}

float4 addPixel(float4 position : SV_Position) : SV_Target {
    const float4 here = seen.Load(int3(position.xy, 0));
    const float tone = here.x, light = here.y, gloss = here.z, what = here.w;
    const float down = cropTop + position.y / frameSize.y * cropHeight;  // how far down the whole picture
    float3 colour;
    if (what < 0.5) {
        // Nothing there: the backdrop, a little lighter towards the bottom.
        colour = lerp(backTop, backBottom, down * down);
    } else if (what < 1.5) {
        colour = inkFor(tone) * (0.3 + 1.1 * light);  // land
    } else if (what < 2.5) {
        colour = inkFor(tone) * (0.08 + 0.9 * light) + gloss;  // water
    } else if (what < 3.5) {
        colour = float3(0.05, 0.042, 0.036) * light;  // cut earth
    } else if (what < 4.5) {
        colour = inkFor(tone) * 0.55 * light;  // cut water
    } else {
        // Sky: the palette's colour behind, cloud in front.
        colour = lerp(inkFor(tone + 0.12 * (down - 0.5)), float3(light, light, light), gloss);
    }
    return float4(pow(saturate(colour), 1.0 / 2.2), 1.0);
}

float4 showPixel(float4 position : SV_Position) : SV_Target {
    return float4(added.Load(int3(position.xy, 0)).rgb / max(samples, 1.0), 1.0);
}
