// A cobweb: why a setting of the rule's number settles down, or does not. Across goes x, up goes
// the next x. The curve is the rule; the straight line is "next x = x". A run goes up or down to
// the curve (that is one go of the rule), then across to the line (the answer becomes the next
// question), and so on. Ordinary precision: this is a drawing, looked at from not very close.
cbuffer Cobweb : register(b0) {
    float2 middle;     // of the picture, in the plane
    float2 reach;      // half its width and half its height
    float2 frameSize;  // in pixels
    float thick;       // half a line's width, in the plane's units
    float number;      // the rule's own number
    float from;        // where the run starts (after any goes that are left out)
    uint map;
    int steps;  // how many goes are drawn
    int spare;
    float colourOffset;
    float colourStretch;
    float least;  // outside these the rule is not followed
    float most;
};

Texture2D palette : register(t0);
SamplerState wrapped : register(s0);

static const float kAway = 1e6;

float applied(float x) {
    if (!(number >= least && number <= most) || !(abs(x) < kAway)) return kAway;
    if (map == 1U) return number * sin(3.14159265 * x);
    if (map == 2U) return x < 0.5 ? number * x : number * (1.0 - x);
    if (map == 3U) return x * x + number;
    if (map == 4U) return number * x * (1.0 - x * x);
    return number * x * (1.0 - x);
}

float steepness(float x) {
    if (map == 1U) return number * 3.14159265 * cos(3.14159265 * x);
    if (map == 2U) return x < 0.5 ? number : -number;
    if (map == 3U) return 2.0 * x;
    if (map == 4U) return number * (1.0 - 3.0 * x * x);
    return number * (1.0 - 2.0 * x);
}

// How far q is from the stretch of straight line from a to b.
float apart(float2 q, float2 a, float2 b) {
    const float2 along = b - a, to = q - a;
    const float t = saturate(dot(to, along) / max(dot(along, along), 1e-30));
    return length(to - along * t);
}

float3 inked(float place) {
    return pow(abs(palette.SampleLevel(wrapped, float2(colourOffset + place * colourStretch, 0.5), 0.0).rgb), 2.2);
}

// How much of a line this thick covers a pixel this far from its middle.
float covered(float distance, float reachOfLine) {
    const float pixel = 2.0 * reach.y / frameSize.y;
    return saturate((reachOfLine - distance) / pixel + 0.5);
}

float4 main(float4 position : SV_Position) : SV_Target {
    const float2 q = middle + (position.xy / frameSize * 2.0 - 1.0) * reach * float2(1.0, -1.0);
    float3 colour = float3(0.0012, 0.0016, 0.0035);  // (the diagram's own background)
    // The line "next x = x", faint.
    colour = lerp(colour, inked(0.3), 0.7 * covered(abs(q.y - q.x) * 0.70710678, thick * 0.7));
    // The run: early goes faint, late ones bright, so that what it settles to stands out.
    float x = from;
    float nearest = 1e30, when = 0.0;
    [loop] for (int j = 0; j < steps; ++j) {
        const float y = applied(x);
        if (!(abs(y) < kAway)) break;
        const float d = min(apart(q, float2(x, x), float2(x, y)), apart(q, float2(x, y), float2(y, y)));
        // (A later go that is as near is the one shown: the cycle is drawn over the way to it.)
        if (d <= nearest + thick * 0.5) {
            nearest = min(nearest, d);
            when = (float(j) + 1.0) / float(steps);
        }
        x = y;
    }
    colour = lerp(colour, inked(0.38 + 0.3 * when), (0.35 + 0.65 * when) * covered(nearest, thick * 0.8));
    // The rule's curve, over everything.
    const float curve = applied(q.x);
    if (abs(curve) < kAway) {
        const float slant = steepness(q.x);
        colour = lerp(colour, inked(0.75), covered(abs(q.y - curve) / sqrt(1.0 + slant * slant), thick * 1.3));
    }
    return float4(pow(saturate(colour), 1.0 / 2.2), 1.0);
}
