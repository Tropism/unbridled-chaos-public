// Turns the bifurcation diagram's counts into the picture. A pixel's brightness goes by how often
// runs have landed in it, against how often they would if every value in the picture were as
// likely as every other; on a logarithmic scale, since a settled value's pixel is hundreds of
// times busier than one in the thick of chaos.
cbuffer Tone : register(b0) {
    float perBin;  // the count a pixel would have by now if the values were spread evenly up the picture
    float gain;
    float top;  // 1 / log(1 + the gain at a Brightness of 1 * the busiest density shown at full brightness)
    float colourOffset;
    float colourSpan;
    uint colourBy;  // 0: how often; 1: order or chaos
    float2 spare;
    float3 background;  // as light, not as stored colour
    float spare1;
};

Texture2D<float4> hits : register(t0);
Texture2D palette : register(t1);
SamplerState wrapped : register(s0);

float4 main(float4 position : SV_Position) : SV_Target {
    const float4 hit = hits.Load(int3(position.xy, 0));
    const float density = perBin > 0.0 ? hit.r / perBin : 0.0;
    // (A pixel that only a few values have landed in is not yet to be believed: it is shown dimmer.
    // Looking closely at the thick of chaos, the first moments of a picture are such specks.)
    const float level = saturate(log(1.0 + gain * density) * top) * lerp(0.4, 1.0, saturate(hit.r / 8.0));
    float place, shown;
    if (colourBy != 0U) {
        // Colour from the runs' own measure of order or chaos; brightness from how many landed.
        // (From a third of the way along the palette for what settles fastest, to its far end for chaos.)
        place = (0.33 + 0.67 * (hit.r > 0.0 ? hit.g / hit.r : 0.0)) * colourSpan;
        shown = pow(level, 0.6);
    } else {
        place = level * colourSpan;
        shown = smoothstep(0.0, 0.12, level);
    }
    float3 colour = palette.SampleLevel(wrapped, float2(colourOffset + place, 0.5), 0.0).rgb;
    colour = pow(max(colour, 0.0), 2.2);  // stored colour to light
    return float4(pow(max(lerp(background, colour, shown), 0.0), 1.0 / 2.2), 1.0);
}
