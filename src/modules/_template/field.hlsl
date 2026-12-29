// The template module's field: rings round the origin. Replace the sum with your own.

#include "kit/shaders/field_view.hlsli"

cbuffer Template : register(b1) {
    float uRingSpacing;  // how far apart the rings are
    float3 uSpare;
};

float main(float4 position : SV_Position) : SV_Target {
    real2 p = fieldPoint(position);
    // 0 or more is coloured from the palette; anything below 0 is painted black.
    return (float)length(p) / uRingSpacing;
}
