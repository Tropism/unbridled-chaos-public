// A drawing's lines (LineCanvas), each as a strip with round ends and a soft edge.
//
// There is no vertex data. Every line is two entries of `drawn`: where it starts and ends (x, y, x, y,
// in the drawing's own units), and then how far along the drawing it comes (0 to 1), how deep the
// branch it is on (0 to 1), which way it points (0 to 1 for once round) and half its width in the
// drawing's units. Six vertices make the strip.
//
// What is kept for each pixel is how much of it the lines cover, and their colours weighted by it:
// lines_resolve.hlsl makes the picture of that. A line thinner than a pixel is drawn a pixel wide
// and fainter, so that it covers as much as it should, and such lines are added up: a great many fine
// lines close together then give an even glow, and not a solid block. A line broader than a pixel
// is laid over what was drawn before it, as ink would be: where two cross, the later one shows, and
// where one carries on from another the joint does not show. (The card's blending does both: see
// Gpu::drawLaidOver.)
cbuffer Lines : register(b0) {
    float2 middle;      // the view's middle, in the drawing's units, to the nearest float
    float2 middleRest;  // ...and what that rounding left out
    float2 frameSize;   // of the target, in pixels
    float perUnit;      // pixels to one of the drawing's units
    float thickness;    // every width is multiplied by this
    uint colourBy;      // 0 how far along, 1 how deep, 2 which way it points
    float colourStart;
    float colourSpan;
    float spare;
};

Buffer<float4> drawn : register(t0);
Texture2D palette : register(t1);
SamplerState wrapped : register(s0);

struct Corner {
    float4 position : SV_Position;
    // Along the line from its start, and across it from its middle, in pixels; how long it is, in
    // pixels; half its width, in pixels.
    float4 data : TEXCOORD0;
    float tint : TEXCOORD1;  // where in the palette
};

Corner vertex(uint id : SV_VertexID) {
    const uint index = id / 6, which = id % 6;
    const float4 ends = drawn[2 * index], more = drawn[2 * index + 1];
    // In pixels from the middle of the frame, y upwards. (Taking the middle away in two parts keeps
    // a deep view steady: the first takes nearly all of it, exactly.)
    const float2 a = ((ends.xy - middle) - middleRest) * perUnit, b = ((ends.zw - middle) - middleRest) * perUnit;
    const float halfWidth = more.w * thickness * perUnit;
    const float reach = max(halfWidth, 0.5) + 1.0;  // the strip's edge is past where the line fades out

    const float2 along = b - a;
    const float span = length(along);
    const float2 forwards = span > 1e-6 ? along / span : float2(1.0, 0.0);
    const float2 sideways = float2(-forwards.y, forwards.x);
    static const float2 kCorners[6] = {float2(0, -1), float2(0, 1), float2(1, -1), float2(1, -1), float2(0, 1), float2(1, 1)};
    const float2 at = kCorners[which];
    const float2 local = float2(at.x > 0.5 ? span + reach : -reach, at.y * reach);
    const float2 pixel = a + forwards * local.x + sideways * local.y;

    Corner corner;
    corner.position = float4(pixel / (0.5 * frameSize), 0.5, 1.0);
    corner.data = float4(local.x, local.y, span, halfWidth);
    const float value = colourBy == 1 ? more.y : (colourBy == 2 ? more.z : more.x);
    corner.tint = colourStart + colourSpan * value;
    return corner;
}

struct Laid {
    float4 light : SV_Target0;  // what the line adds: its colour by its cover, and its cover
    float4 hides : SV_Target1;  // how much of what was there before it hides
};

Laid pixel(Corner corner) {
    const float along = corner.data.x, across = corner.data.y, span = corner.data.z, halfWidth = corner.data.w;
    // How much of this pixel's length, along the line, the line runs through: the pixel's own
    // length where the line passes right through it, less at the line's two ends, and never more
    // than the line is long. Lines that carry on from one another then make one, with no joint
    // showing, and a line shorter than a pixel gives its due wherever in the pixel it falls.
    const float lengthways = min(saturate(0.5 + min(along, span - along)), span);
    // The same across it. A line thinner than a pixel is drawn a pixel wide and fainter by as much.
    const float sideways = halfWidth >= 0.5 ? saturate(halfWidth + 0.5 - abs(across)) : saturate(1.0 - abs(across)) * (halfWidth / 0.5);
    const float blunt = lengthways * sideways;
    // A line with some width to it has round ends, so that a corner has no notch in it: how far
    // this pixel is from the line, from its nearer end past the ends, says how much is covered.
    const float away = length(float2(along - clamp(along, 0.0, span), across));
    const float rounded = saturate(halfWidth + 0.5 - away);
    // Fine lines are blunt and are added up, which is exact; broad ones are round and lie over what
    // was drawn before, as ink does. Between half a pixel and a pixel and a half of half width a
    // line is partly each, so that nothing changes suddenly as the view closes in.
    const float inky = saturate(halfWidth - 0.5);
    const float cover = lerp(blunt, rounded, inky);

    float3 colour = palette.Sample(wrapped, float2(corner.tint, 0.5)).rgb;
    colour = pow(max(colour, 0.0), 2.2);  // stored colour to light
    // A line must be seen whatever the palette: a dark colour is lifted, keeping its hue, until its
    // strongest part is a third of full light, and towards a palette's black it turns to grey.
    const float top = max(colour.r, max(colour.g, colour.b));
    const float3 lifted = colour * (max(top, 0.35) / max(top, 1e-4));
    colour = lerp(float3(0.35, 0.35, 0.35), lifted, saturate(top / 0.02));

    Laid laid;
    laid.light = float4(colour * cover, cover);
    const float hidden = cover * inky;
    laid.hides = float4(hidden, hidden, hidden, hidden);
    return laid;
}
