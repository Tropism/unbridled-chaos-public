// Turns what the lines added up into the picture: each pixel is the lines' colour there, over the
// background, by as much as the lines cover it. Where lines lie on top of each other (at every
// corner, where one line's round end is on the next one's) the pixel is covered once, not twice.
cbuffer Resolve : register(b0) {
    float3 background;  // as light, not as stored colour
    float brightness;   // how much of a pixel a line that covers it is taken to cover
};

Texture2D added : register(t0);

float4 main(float4 position : SV_Position) : SV_Target {
    const float4 sum = added.Load(int3(position.xy, 0));
    const float3 lines = sum.a > 1e-6 ? sum.rgb / sum.a : background;
    const float covered = saturate(sum.a * brightness);
    const float3 colour = lerp(background, lines, covered);
    return float4(pow(max(colour, 0.0), 1.0 / 2.2), 1.0);  // light back to stored colour
}
