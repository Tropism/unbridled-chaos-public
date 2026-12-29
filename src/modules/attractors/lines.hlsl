// The trails of an attractor's points, drawn as soft glowing lines that add their light together.
//
// There is no vertex data. Every place of every trail is in `places` (4 numbers each: x, y, z, and the
// point's speed there from 0 to 1, or -1 where a trail is broken), in rows of `points`, one row per
// time step, used round and round: row `head` is the newest. Six vertices make the strip between one
// place and the one before it.
cbuffer Lines : register(b0) {
    float3 eye;
    float scaleX;
    float3 right;
    float scaleY;
    float3 up;
    float offsetX;
    float3 forward;
    float offsetY;
    float nearest;     // nothing closer to the camera than this is drawn
    float halfWidth;   // half a strip's width in pixels, for a line at the distance of what is looked at
    float2 frameSize;  // of the target, in pixels
    uint points;       // trails
    uint slots;        // rows in `places`
    uint head;         // the newest row
    uint shown;        // how many places of each trail are drawn, newest first
    float colourOffset;
    float colourSpan;
    float brightness;
    uint pair;         // 1: just two trails, each its own colour
    float focusDepth;  // how far away what is looked at is
    float3 spare;
};

Buffer<float4> places : register(t0);
Texture2D palette : register(t1);
SamplerState wrapped : register(s0);

struct Corner {
    float4 position : SV_Position;
    // Across the strip (-1 to 1); along the trail (0 newest, 1 oldest); colour (0 to 1); and how far
    // behind the trail's leading end this is, in half-widths (below 0: out in front of it, in its round tip).
    float4 data : TEXCOORD0;
};

// A point of space in the camera's own right, up and forward.
float3 seen(float3 p) {
    const float3 v = p - eye;
    return float3(dot(v, right), dot(v, up), dot(v, forward));
}

// Where that lands in the frame, in pixels from its middle, y upwards.
float2 landed(float3 v) {
    return float2(v.x * scaleX - offsetX * v.z, v.y * scaleY - offsetY * v.z) / v.z * 0.5 * frameSize;
}

Corner vertex(uint id : SV_VertexID) {
    Corner corner;
    corner.position = float4(3.0, 3.0, 0.5, 1.0);  // off the picture: what a strip that is not drawn collapses to
    corner.data = 0.0;

    const uint strip = id / 6, which = id % 6;
    const uint trail = strip % points, back = strip / points;
    const uint newer = (head + slots - back) % slots, older = (head + 2 * slots - back - 1) % slots;
    const float4 a = places[newer * points + trail], b = places[older * points + trail];
    if (a.w < 0.0 || b.w < 0.0) return corner;  // the trail is broken here

    float3 va = seen(a.xyz), vb = seen(b.xyz);
    if (va.z < nearest && vb.z < nearest) return corner;  // all of it behind the camera
    // One end behind: cut the strip off where it passes the nearest distance.
    if (va.z < nearest)
        va = lerp(vb, va, (vb.z - nearest) / (vb.z - va.z));
    else if (vb.z < nearest)
        vb = lerp(va, vb, (va.z - nearest) / (va.z - vb.z));

    const float2 pa = landed(va), pb = landed(vb);
    const float2 along = pb - pa;
    const float span = length(along);
    // A point that has come to rest has no direction to go in: any will do, for the dot drawn below.
    const bool resting = span <= 1e-4;
    const float2 forwards = resting ? float2(1.0, 0.0) : along / span;  // towards the older end
    const float2 sideways = float2(-forwards.y, forwards.x);

    // Two triangles: (end, side) for each of the six vertices.
    static const float2 kCorners[6] = {float2(0, -1), float2(0, 1), float2(1, -1), float2(1, -1), float2(0, 1), float2(1, 1)};
    const float2 at = kCorners[which];
    // Nearer lines are wider, within reason, as nearer things are.
    const float wide = halfWidth * clamp(focusDepth / lerp(va.z, vb.z, at.x), 0.5, 3.0);
    float2 pixel = lerp(pa, pb, at.x) + sideways * (at.y * wide);
    // The newest strip of a trail reaches half a width past the point itself, to give the trail a round
    // tip there and not a square end.
    float behind = 100.0;
    if (back == 0) {
        if (resting) {
            // No line to draw, so the tip is drawn both ways: a round dot where the point sits. (Marked
            // by taking 200 off, since here the far end counts as out in front too.)
            const float way = at.x > 0.5 ? 1.0 : -1.0;
            pixel += forwards * (way * wide);
            behind = way - 200.0;
        } else {
            behind = at.x > 0.5 ? span / wide : -1.0;
            if (at.x < 0.5) pixel -= forwards * wide;
        }
    }

    corner.position = float4(pixel / (0.5 * frameSize), 0.5, 1.0);
    corner.data.x = at.y;
    corner.data.y = (back + at.x) / max(float(shown) - 1.0, 1.0);
    corner.data.z = pair != 0 ? trail : lerp(a.w, b.w, at.x);
    corner.data.w = behind;
    return corner;
}

float4 pixel(Corner corner) : SV_Target {
    // How far from the trail's middle line, squared: out in front of the tip, how far from the tip.
    const float ahead = corner.data.w < -100.0 ? corner.data.w + 200.0 : min(corner.data.w, 0.0);
    const float across = corner.data.x * corner.data.x + ahead * ahead;
    // A bright thread down the middle and a faint glow out to the strip's edge.
    const float glow = exp(-across * 24.0) + 0.09 * exp(-across * 3.5);
    // The trail fades towards its tail, and is brightest just behind the point that is leaving it.
    const float fade = pow(saturate(1.0 - corner.data.y), 1.5) + 1.5 * exp(-corner.data.y * 45.0);
    // Many trails are coloured by how fast the point was going, starting a little way into the palette
    // (most palettes start at black, and a point at rest should still be seen). Two are each given a
    // colour of their own from the palette, made bright enough to tell apart whatever the palette.
    const float place = pair != 0 ? 0.3 + 0.32 * corner.data.z : 0.1 + colourSpan * corner.data.z;
    float3 colour = palette.Sample(wrapped, float2(colourOffset + place, 0.5)).rgb;
    colour = pow(max(colour, 0.0), 2.2);  // stored colour to light
    if (pair != 0) {
        const float top = max(colour.r, max(colour.g, colour.b));
        colour = top > 0.02 ? colour * (max(top, 0.6) / top) : float3(0.6, 0.6, 0.6);
    }
    colour = max(colour, 0.012);       // a palette's black is still a faint thread, not a hole
    return float4(colour * (brightness * fade * glow), 1.0);
}
