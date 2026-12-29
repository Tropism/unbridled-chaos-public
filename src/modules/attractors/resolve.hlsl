// Turns the light the trails have added up into the picture: however much light there is, it only
// approaches white, so crossings glow hot without going flat.
cbuffer Resolve : register(b0) {
    float3 background;  // as light, not as stored colour
    float spare;
};

Texture2D light : register(t0);

float4 main(float4 position : SV_Position) : SV_Target {
    const float3 added = light.Load(int3(position.xy, 0)).rgb;
    const float3 lit = 1.0 - exp(-added);
    const float3 colour = background + (1.0 - background) * lit;
    return float4(pow(max(colour, 0.0), 1.0 / 2.2), 1.0);  // light back to stored colour
}
