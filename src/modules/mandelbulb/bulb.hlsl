// The Mandelbulb, worked out for every pixel: the pixel's line of sight is followed until it
// reaches the bulb, and what is found there (what colour it goes by, how the light falls on it) is
// written down for colour.hlsl to turn into colours. The sums are Bulb.h's, and the tests check
// one against the other: keep them in step.
//
// With FIELD defined the output's first number is how far along the line the bulb was reached,
// for the tests (-1000 where it was not).
cbuffer Bulb : register(b0) {
    // The lens (kit/Orbit.h): where the camera is and which way its picture's axes point.
    float3 eye;
    float scaleX;
    float3 right;
    float scaleY;
    float3 up;
    float offsetX;
    float3 forward;
    float offsetY;
    float2 frameSize;  // of the target, in pixels
    float2 jitter;     // added to the pixel's middle: each sample that is averaged has its own
    float3 light;      // towards the light
    float pixelAngle;  // between neighbouring pixels' lines of sight
    float power;
    float bound;     // no point of the bulb is further from the middle (with a little room)
    uint most;       // goes a point is followed for
    uint shadows;    // whether the bulb's shadow on itself is worked out
    uint colourBy;   // 0: the nearest the point came to the middle; 1: how far out the place is
    float nearRange;  // the range of what is circled: the light's sums measure against it
    float2 spare;
};

static const float kBailout = 4.0;
static const int kMostStrides = 400;
static const float kStride = 0.7;
static const float kFine = 0.5;
static const float kFinest = 2e-7;
static const float kNothing = -1.0, kWithin = -2.0;

void sightOf(float2 pixel, out float3 origin, out float3 direction) {
    const float2 at = pixel + jitter;
    const float nx = at.x / frameSize.x * 2.0 - 1.0, ny = 1.0 - at.y / frameSize.y * 2.0;
    origin = eye;
    direction = normalize(forward + right * ((nx + offsetX) / scaleX) + up * ((ny + offsetY) / scaleY));
}

// White and Nylander's nth power (powered of Bulb.h). `r` is the point's distance from the middle.
float3 powered(float3 v, float r) {
    if (!(r > 1e-30)) return float3(0.0, 0.0, 0.0);
    // (By the arc tangent: near the pole the arc cosine of z / r loses the angle in single
    // precision.)
    const float theta = atan2(length(v.xy), v.z);
    const float phi = (v.x == 0.0 && v.y == 0.0) ? 0.0 : atan2(v.y, v.x);
    const float size = pow(abs(r), power), across = sin(power * theta);
    return size * float3(across * cos(power * phi), across * sin(power * phi), cos(power * theta));
}

// About how far c is from the bulb, 0 if it is in it (fateOf of Bulb.h). `nearest` is the nearest
// the point came to the middle on its way.
float away(float3 c, out float nearest) {
    float3 v = c;
    float r = length(v), slope = 1.0;
    nearest = r;
    [loop] for (uint i = 0; i < most; ++i) {
        if (r > kBailout) break;
        slope = power * pow(abs(r), power - 1.0) * slope + 1.0;
        v = powered(v, r) + c;
        r = length(v);
        nearest = min(nearest, r);
    }
    return r > kBailout ? 0.5 * log(r) * r / slope : 0.0;
}
float away(float3 c) {
    float unused;
    return away(c, unused);
}

float4 seePixel(float4 position : SV_Position) : SV_Target {
#ifdef FIELD
    const float4 nothing = float4(-1000.0, 0.0, 0.0, kNothing);
#else
    const float4 nothing = float4(0.0, 0.0, 0.0, kNothing);
#endif
    float3 origin, direction;
    sightOf(position.xy, origin, direction);
    // The ball that holds the bulb: the line is followed from where it goes in to where it comes
    // out.
    const float along = dot(origin, direction), inside = along * along - (dot(origin, origin) - bound * bound);
    if (!(inside > 0.0)) return nothing;
    const float root = sqrt(inside), leave = -along + root;
    if (!(leave > 0.0)) return nothing;
    float range = max(-along - root, 0.0);

    bool reached = false, left = false;
    float nearest = 0.0, fine = kFinest;
    int strides = 0;
    [loop] for (; strides < kMostStrides; ++strides) {
        const float gap = away(origin + direction * range, nearest);
        fine = max(range * pixelAngle * kFine, kFinest);
        if (gap < fine) {
            reached = true;
            break;
        }
        range += gap * kStride;
        if (range > leave) {
            left = true;
            break;
        }
    }
    if (left) return nothing;
    // (Out of strides without leaving: a line skimming the surface. What it skims is shown.)
    // The camera is in the bulb.
    if (reached && strides == 0 && range == 0.0) return float4(0.0, 0.0, 0.0, kWithin);
#ifdef FIELD
    return float4(range, 0.0, 0.0, 0.0);
#else
    const float3 at = origin + direction * range;
    if (!reached) away(at, nearest);

    // Which way the surface faces: the way the distance grows fastest, from four places round it.
    const float h = max(fine, 4e-6 * max(length(at), 0.25));
    const float3 a = float3(1.0, -1.0, -1.0), b = float3(-1.0, -1.0, 1.0), c = float3(-1.0, 1.0, -1.0), d = float3(1.0, 1.0, 1.0);
    float3 facing = a * away(at + a * h) + b * away(at + b * h) + c * away(at + c * h) + d * away(at + d * h);
    facing = dot(facing, facing) > 0.0 ? normalize(facing) : -direction;
    // (A surface seen edge on can come out facing away, from the roughness of the estimate.)
    if (dot(facing, direction) > 0.0) facing = normalize(facing - direction * dot(facing, direction) * 1.05);

    // Lengths for the light are measured against how far off the thing looked at is, so that a
    // close view is lit as a far one is.
    const float unit = max(nearRange, 1e-4);

    // How much of the sky the place can see: the distance is asked a few steps out from the
    // surface, and comes back short where other parts of the bulb crowd in.
    float open = 1.0, weight = 0.5;
    for (int k = 1; k <= 5; ++k) {
        const float off = unit * 0.012 * float(k * k);
        open -= weight * saturate(1.0 - away(at + facing * off) / off);
        weight *= 0.6;
    }
    open = saturate(open);

    // The light: how squarely it falls, and whether the bulb is in its own way (soft at the edges,
    // by how nearly the line to the light was blocked).
    float fall = saturate(dot(facing, light));
    if (shadows != 0U && fall > 0.0) {
        float along2 = max(fine * 4.0, unit * 0.002), clear = 1.0;
        const float3 from = at + facing * fine * 2.0;
        [loop] for (int j = 0; j < 80; ++j) {
            const float3 place = from + light * along2;
            if (dot(place, place) > bound * bound) break;
            const float gap = away(place);
            if (gap < fine * 0.5) {
                clear = 0.0;
                break;
            }
            clear = min(clear, 10.0 * gap / along2);
            along2 += gap * kStride;
        }
        fall *= saturate(clear);
    }
    const float shine = pow(saturate(dot(facing, normalize(light - direction))), 40.0) * fall;

    const float tone = colourBy == 0U ? nearest : length(at) / bound;
    return float4(tone, fall, open, shine);
#endif
}
