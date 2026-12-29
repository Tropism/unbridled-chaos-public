// Turns the counts into the picture. A pixel's brightness goes by how often points have landed in it,
// measured against how often they would if they were spread evenly over the picture's box: so the picture
// keeps its brightness while it builds up, and whatever its size. The scale is logarithmic, as an eye's
// or a film's is, because the busiest places are thousands of times busier than the quiet ones.
cbuffer Tone : register(b0) {
    float perBin;  // the count a pixel would have by now if the points were spread evenly
    float gain;
    float top;  // 1 / log(1 + the gain at a Brightness of 1 * the busiest density shown at full brightness)
    float colourOffset;
    float colourSpan;
    uint colourBy;  // 0: how often; 1: the points' third number (how far they had jumped, say)
    // While a new count is still thin, the last good picture is shown through it, moved and scaled to
    // where its part of the plane now is. `fresh` is how much of what is shown is the new count (1: all).
    float fresh;
    float backdropScale;  // one pixel of this picture is this many of the old one's
    float2 backdropShift;  // and its middle is this far from the old one's, in the old one's pixels
    float2 size;           // of the picture, in pixels
    float3 background;     // as light, not as stored colour
    float spare;
};

Texture2D<float4> hits : register(t0);
Texture2D palette : register(t1);
Texture2D backdrop : register(t2);
SamplerState wrapped : register(s0);

float4 main(float4 position : SV_Position) : SV_Target {
    const float4 hit = hits.Load(int3(position.xy, 0));
    const float density = perBin > 0.0 ? hit.r / perBin : 0.0;
    const float level = saturate(log(1.0 + gain * density) * top);
    float place, shown;
    if (colourBy != 0) {
        // Colour from the average third number of the points that landed here; brightness from how many.
        place = hit.r > 0.0 ? hit.g / hit.r : 0.0;
        shown = pow(level, 0.8);
    } else {
        // Colour from how many, along the palette; the faintest places fade into the background.
        place = level;
        shown = smoothstep(0.0, 0.15, level);
    }
    float3 colour = palette.Sample(wrapped, float2(colourOffset + colourSpan * place, 0.5)).rgb;
    colour = pow(max(colour, 0.0), 2.2);  // stored colour to light
    float3 lit = lerp(background, colour, shown);
    if (fresh < 1.0) {
        const float2 old = (position.xy - 0.5 * size) * backdropScale + backdropShift + 0.5 * size;
        float3 before = background;
        // (Kept half a pixel in from the edge: the sampler wraps, and would mix in the far side.)
        if (old.x >= 0.0 && old.y >= 0.0 && old.x < size.x && old.y < size.y)
            before = pow(max(backdrop.SampleLevel(wrapped, clamp(old, 0.5, size - 0.5) / size, 0.0).rgb, 0.0), 2.2);
        lit = lerp(before, lit, fresh);
    }
    return float4(pow(max(lit, 0.0), 1.0 / 2.2), 1.0);
}
