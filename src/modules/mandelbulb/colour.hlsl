// Colours for the Mandelbulb. bulb.hlsl has said, for each pixel, what its colour goes by (its
// tone), how much light falls there, how much of the sky it can see and how much it shines; here
// that becomes a colour from the palette. A change of colours shows at once by repeating only this.
//
// Several samples, each a little off the pixel's middle, are added up (addPixel) and their average
// shown (showPixel): that is what smooths the edges.
cbuffer Colour : register(b0) {
    float offset;      // slides the colours along the palette's loop
    float stretch;     // and spreads them
    float samples;     // showPixel: how many have been added up
    float cropTop;     // the part of the whole picture this frame is, down from the top
    float3 backTop;    // the backdrop's colours, as light
    float cropHeight;
    float3 backBottom;
    float spare;
    float2 frameSize;
    float2 spare2;
};

Texture2D<float4> seen : register(t0);
Texture2D palette : register(t1);
Texture2D<float4> added : register(t0);
SamplerState wrapped : register(s0);

float4 wholeVertex(uint id : SV_VertexID) : SV_Position {
    return float4(float((id << 1) & 2U) * 2.0 - 1.0, 1.0 - float(id & 2U) * 2.0, 0.0, 1.0);
}

// The palette's colour for a tone, as light.
float3 inkFor(float tone) {
    return pow(abs(palette.SampleLevel(wrapped, float2(offset + tone * stretch, 0.5), 0.0).rgb), 2.2);
}

float4 addPixel(float4 position : SV_Position) : SV_Target {
    const float4 here = seen.Load(int3(position.xy, 0));
    const float tone = here.x, fall = here.y, open = here.z, shine = here.w;
    // How far down the whole picture.
    const float down = cropTop + position.y / frameSize.y * cropHeight;
    float3 colour;
    if (shine < -1.5) {
        // The camera is inside the bulb: nothing to see but that.
        colour = inkFor(0.5) * 0.06;
    } else if (shine < -0.5) {
        // Nothing there: the backdrop, a little lighter towards the bottom.
        colour = lerp(backTop, backBottom, down * down);
    } else {
        // Light from the sky all round, less of it in the hollows; the lamp; and its shine.
        const float3 ink = inkFor(tone);
        colour = ink * (0.42 * open + 1.15 * fall * (0.4 + 0.6 * open)) + 0.25 * shine;
    }
    return float4(pow(saturate(colour), 1.0 / 2.2), 1.0);
}

float4 showPixel(float4 position : SV_Position) : SV_Target {
    return float4(added.Load(int3(position.xy, 0)).rgb / max(samples, 1.0), 1.0);
}
