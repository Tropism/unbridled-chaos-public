// Makes the soft, blurred copy of the picture that shows through the floating panels (the "frosted
// glass" look), and copies the picture itself to the screen.

Texture2D<float4> uSource : register(t0);
SamplerState uLinear : register(s0);

cbuffer Backdrop : register(b0) {
    float2 uTargetSize;  // the size, in pixels, of what is being drawn into
    float2 uTexel;       // one pixel of the source, as a fraction of the source
    float2 uStep;        // blur only: the gap between samples, as a fraction of the source
    float2 uSpare;
};

// The source at a point given as a fraction of it, never reaching past its edges (the sampler wraps).
float3 source(float2 at) {
    return uSource.SampleLevel(uLinear, clamp(at, uTexel * 0.5, 1.0 - uTexel * 0.5), 0).rgb;
}

// The picture as it is, pixel for pixel.
float4 copy(float4 position : SV_Position) : SV_Target {
    return float4(uSource.Load(int3(position.xy, 0)).rgb, 1.0);
}

// A quarter-size copy: each pixel is the average of the 4 x 4 block it covers (four samples, each of
// which the sampler averages from 2 x 2).
float4 shrink(float4 position : SV_Position) : SV_Target {
    float2 at = position.xy / uTargetSize;
    float3 sum = source(at + uTexel * float2(-1.0, -1.0)) + source(at + uTexel * float2(1.0, -1.0)) +
                 source(at + uTexel * float2(-1.0, 1.0)) + source(at + uTexel * float2(1.0, 1.0));
    return float4(sum * 0.25, 1.0);
}

// One direction of a soft blur: nine samples along uStep, weighted as a bell curve.
float4 blur(float4 position : SV_Position) : SV_Target {
    static const float weights[5] = {0.2270270, 0.1945946, 0.1216216, 0.0540541, 0.0162162};
    float2 at = position.xy / uTargetSize;
    float3 sum = source(at) * weights[0];
    for (int i = 1; i < 5; ++i) sum += (source(at + uStep * i) + source(at - uStep * i)) * weights[i];
    return float4(sum, 1.0);
}
