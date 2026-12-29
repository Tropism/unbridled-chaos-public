// Included by every field shader: tells it which point of the plane each pixel stands for.
//
// A field shader is compiled twice, once plain and once with UC_DOUBLE defined. Write it with `real`
// and `real2` and it works at both precisions: single precision is quicker and is used for shallow
// views; double precision takes over when a view is too deep for single.
//
//     #include "kit/shaders/field_view.hlsli"
//     float main(float4 position : SV_Position) : SV_Target {
//         real2 c = fieldPoint(position);
//         ...
//         return value;   // 0 or more: coloured from the palette.  Below 0: painted black.
//     }
//
// The shader's own constants go in register b1.

#ifdef UC_DOUBLE
typedef double real;
typedef double2 real2;
#else
typedef float real;
typedef float2 real2;
#endif

cbuffer FieldView : register(b0) {
#ifdef UC_DOUBLE
    double2 uCentre;    // the view's centre
    double uPixelSize;  // the size of one full-resolution pixel
    double uSpare0;
#else
    uint4 uCentreBits;  // the same 32 bytes, which single precision cannot read
    uint4 uPixelBits;
#endif
    float2 uCentreF;
    float uPixelSizeF;
    float uPixelScale;  // how many full-resolution pixels one pixel of this target covers (above 1 for rough drafts)
    float2 uHalfSize;   // half the full-resolution picture, in pixels
    float2 uSpare1;
};

real2 fieldPoint(float4 position) {
    float2 offset = position.xy * uPixelScale - uHalfSize;  // in pixels, from the picture's centre
#ifdef UC_DOUBLE
    return double2(uCentre.x + (double)offset.x * uPixelSize, uCentre.y - (double)offset.y * uPixelSize);
#else
    return float2(uCentreF.x + offset.x * uPixelSizeF, uCentreF.y - offset.y * uPixelSizeF);
#endif
}
