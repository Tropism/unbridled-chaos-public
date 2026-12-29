// Throws every one of a CountCanvas's points at the picture: each adds one to the count of the pixel
// it lands in, and its third number (how far it had just jumped, say) to that pixel's total, for
// colouring by.
cbuffer View : register(b0) {
    float2 middle;      // of the picture, in the plane...
    float2 middleRest;  // ...and what was left over when that was rounded to a float
    float2 reach;       // half the picture's width, and half its height
    uint side;          // the points are a square this many a side
    float tagUnit;      // a third number this large counts as 1
    float tagLowest;    // above 0: the third number goes by its logarithm, this much counting as 0
    float tagSpan;      // ...and 1 / log(tagUnit / tagLowest)
    float2 viewSpare;
};

Texture2D<float4> places : register(t0);

struct Landed {
    float4 position : SV_Position;
    float jump : TEXCOORD0;
};

Landed vertex(uint id : SV_VertexID) {
    const float4 p = places.Load(int3(id % side, id / side, 0));
    Landed landed;
    landed.position = float4(((p.xy - middle) - middleRest) / reach, 0.5, 1.0);
    landed.jump = tagLowest > 0.0 ? saturate(log(max(p.z, tagLowest) / tagLowest) * tagSpan) : saturate(p.z / tagUnit);
    return landed;
}

float4 pixel(Landed landed) : SV_Target {
    return float4(1.0, landed.jump, 0.0, 0.0);
}
