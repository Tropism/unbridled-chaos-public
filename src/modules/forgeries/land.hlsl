// The fractal forgeries' surface, worked out for every pixel: what is seen there, how high it is and
// how the light falls on it. colour.hlsl turns that into colours. The sums are Heights.h's, and the
// tests check one against the other: keep them in step.
//
// Four pictures of the one surface, each an entry point here:
//   landscapePixel  a square block of it, seen from outside (the line of sight is followed to the land)
//   mapPixel        flat, from above
//   cloudsPixel     flat, as a sky: the high ground is cloud
//   planetPixel     a globe (its surface is the same pile of layers, made in space instead of on a plane)
// and gridPixel fills the table of heights the landscape uses to stride over empty air.
//
// With FIELD defined the output's first number is the height itself (z), for the tests.
cbuffer Forge : register(b0) {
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
    float2 jitter;     // added to the pixel's middle: each of the samples that are averaged has its own
    float3 sun;        // towards the sun
    float pixelAngle;  // between neighbouring pixels' lines of sight
    // The layers too wide to see as bumps, as a tilted, gently curved sheet (Window in Heights.h), in z.
    float sheetBase, sheetX, sheetY, sheetXX;
    float sheetXY, sheetYY;
    float seaZ;  // the sea's surface
    float topZ;  // the block's top and underside
    float bottomZ;
    float band;   // the land is never further above the table of heights than this
    float steep;  // about how steep the steepest slopes are
    float toneBase;  // tone = toneBase + z * tonePerZ (see paletteAt in Heights.h)
    float tonePerZ;
    float bumpiness;  // the globe: how much its heights tilt the light
    float coverZ;     // clouds: where cloud begins
    float perSoft;    // and how quickly it thickens above that
    uint count;        // full layers
    uint gridCount;    // how many of them the table holds
    uint globeLayers;  // the globe's
    uint gridSide;     // squares along a side of the table
    float globeSea;    // the globe's sea level, as a height
    float skyTone;     // clouds: the sky's tone
    float planeHeight;  // map and clouds: the window's sides to the frame's height
    float part;         // and how much of the whole picture's height the frame is (less than 1 for a poster's tile)
    uint4 cells[24];    // each full layer: the grid square the window's middle is in (x, y), its salt, and the globe layer's salt
    float4 grids[24];   // how far across that square the middle is (x, y), grid squares to a side of the window, amplitude as z
    float4 globes[16];  // each globe layer: amplitude, and its grid's shift
    float4 tones[24];   // each full layer: what a unit of its sheet adds to the tone, over half its height (toneExtra)
};

Texture2D<float> grid : register(t0);

static const float kNothing = 0.0, kLand = 1.0, kWater = 2.0, kEarthSide = 3.0, kWaterSide = 4.0, kSky = 5.0;
static const int kMarchSteps = 200;
static const float kShoreTone = 0.004;

// ---- The noise (mixed, slopeAt, fade, bumpAt and layerAt of Heights.h) ----

uint mixed(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

float2 slopeAt(uint ix, uint iy, uint salt) {
    const uint h = mixed(ix ^ mixed(iy ^ salt));
    return float2(float(h & 0xFFFFU), float(h >> 16)) / 32767.5 - 1.0;
}

float2 fade(float2 t) {
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
}

float bumpAt(uint2 cell, float2 f, uint salt) {
    const float2 g00 = slopeAt(cell.x, cell.y, salt), g10 = slopeAt(cell.x + 1U, cell.y, salt);
    const float2 g01 = slopeAt(cell.x, cell.y + 1U, salt), g11 = slopeAt(cell.x + 1U, cell.y + 1U, salt);
    const float n00 = dot(g00, f);
    const float n10 = dot(g10, f - float2(1.0, 0.0));
    const float n01 = dot(g01, f - float2(0.0, 1.0));
    const float n11 = dot(g11, f - float2(1.0, 1.0));
    const float2 w = fade(f);
    return n00 + w.x * (n10 - n00) + w.y * (n01 - n00) + w.x * w.y * (n00 - n10 - n01 + n11);
}

float layerAt(uint i, float2 uv) {
    const float2 g = grids[i].xy + uv * grids[i].z;
    const float2 c = floor(g);
    const uint2 cell = cells[i].xy + uint2(int2(c));
    return grids[i].w * bumpAt(cell, g - c, cells[i].z);
}

// The land's height at (u, v) of the window, as z, from the first n full layers.
float heightZ(float2 uv, uint n) {
    float z = sheetBase + sheetX * uv.x + sheetY * uv.y + 0.5 * (sheetXX * uv.x * uv.x + 2.0 * sheetXY * uv.x * uv.y + sheetYY * uv.y * uv.y);
    [loop] for (uint i = 0; i < n; ++i) z += layerAt(i, uv);
    return z;
}

// The same, with what the fine layers add to the tone (toneAt of Heights.h).
float2 heightAndExtra(float2 uv, uint n) {
    float z = sheetBase + sheetX * uv.x + sheetY * uv.y + 0.5 * (sheetXX * uv.x * uv.x + 2.0 * sheetXY * uv.x * uv.y + sheetYY * uv.y * uv.y);
    float extra = 0.0;
    [loop] for (uint i = 0; i < n; ++i) {
        const float2 g = grids[i].xy + uv * grids[i].z;
        const float2 c = floor(g);
        const float bump = bumpAt(cells[i].xy + uint2(int2(c)), g - c, cells[i].z);
        z += grids[i].w * bump;
        extra += tones[i].x * bump;
    }
    return float2(z, extra);
}

// The tone of land or sea bed at height z: land's never below the shore's, the sea bed's never above it.
float toneOf(float z, float extra) {
    const float tone = toneBase + z * tonePerZ + extra;
    return z < seaZ ? min(tone, -kShoreTone) : max(tone, kShoreTone);
}

// The table's height at (u, v), blended between its four nearest numbers (gridZ of Heights.h).
float gridZ(float2 uv) {
    const float side = float(gridSide);
    const float2 g = clamp((uv + 0.5) * side, 0.0, side);
    const int2 i = min(int2(g), int(gridSide) - 1);
    const float2 f = g - float2(i);
    const float a = grid.Load(int3(i, 0)), b = grid.Load(int3(i + int2(1, 0), 0));
    const float c = grid.Load(int3(i + int2(0, 1), 0)), d = grid.Load(int3(i + int2(1, 1), 0));
    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}

// ---- The globe's noise (slope3At, bump3At and globeHeight of Heights.h) ----

float3 slope3At(uint ix, uint iy, uint iz, uint salt) {
    const uint h = mixed(ix ^ mixed(iy ^ mixed(iz ^ salt)));
    return float3(float(h & 0x7FFU) / 1023.5, float((h >> 11) & 0x7FFU) / 1023.5, float(h >> 22) / 511.5) - 1.0;
}

float bump3At(float3 g, uint salt) {
    const float3 c = floor(g);
    const float3 f = g - c;
    const uint3 cell = uint3(int3(c));
    float corner[8];
    [unroll] for (uint n = 0; n < 8; ++n) {
        const uint3 o = uint3(n & 1U, (n >> 1) & 1U, n >> 2);
        corner[n] = dot(slope3At(cell.x + o.x, cell.y + o.y, cell.z + o.z, salt), f - float3(o));
    }
    const float3 w = float3(fade(f.xy), fade(f.zz).x);
    const float front = lerp(lerp(corner[0], corner[1], w.x), lerp(corner[2], corner[3], w.x), w.y);
    const float back = lerp(lerp(corner[4], corner[5], w.x), lerp(corner[6], corner[7], w.x), w.y);
    return lerp(front, back, w.z);
}

static const float kGlobeGrain = 1.7;

float globeHeight(float3 direction) {
    float sum = 0.0;
    [loop] for (uint i = 0; i < globeLayers; ++i)
        sum += globes[i].x * bump3At(direction * (kGlobeGrain * float(1U << i)) + globes[i].yzw, cells[i].w);
    return sum;
}

// ---- Lines of sight ----

void sightOf(float2 pixel, out float3 origin, out float3 direction) {
    const float2 at = pixel + jitter;
    const float nx = at.x / frameSize.x * 2.0 - 1.0, ny = 1.0 - at.y / frameSize.y * 2.0;
    origin = eye;
    direction = normalize(forward + right * ((nx + offsetX) / scaleX) + up * ((ny + offsetY) / scaleY));
}

// A place of the flat pictures: (u, v) of the window for a pixel.
float2 planeOf(float2 pixel) {
    const float2 at = pixel + jitter;
    return float2(at.x - 0.5 * frameSize.x, 0.5 * frameSize.y - at.y) / frameSize.y * planeHeight;
}

float4 answer(float tone, float z, float light, float gloss, float what) {
#ifdef FIELD
    return float4(z, light, gloss, what);
#else
    return float4(tone, light, gloss, what);
#endif
}

// ---- The table of heights ----

float gridPixel(float4 position : SV_Position) : SV_Target {
    const float2 uv = floor(position.xy) / float(gridSide) - 0.5;
    return heightZ(uv, gridCount);
}

// ---- The landscape (seenAlong of Heights.h, then the light) ----

float3 inBlock(float3 origin, float3 direction, float t) {
    float3 p = origin + direction * t;
    p.xy = clamp(p.xy, -0.5, 0.5);
    return p;
}

// How much of the sun reaches a place: the line towards it is followed over the table of heights.
float sunReaching(float3 from) {
    float reaching = 1.0;
    float t = 0.004;
    [loop] for (int i = 0; i < 48; ++i) {
        const float3 p = from + sun * t;
        if (abs(p.x) > 0.5 || abs(p.y) > 0.5 || p.z > topZ) break;
        const float clear = p.z - gridZ(p.xy);
        if (clear < -band) return 0.0;
        // A near miss dims it: the nearer the miss to the place, the sharper the shadow's edge.
        reaching = min(reaching, saturate(0.5 + 10.0 * (clear + 0.5 * band) / t));
        t += max(0.003, 0.6 * clear);
    }
    return reaching;
}

float4 landscapePixel(float4 position : SV_Position) : SV_Target {
    float3 origin, direction;
    sightOf(position.xy, origin, direction);
    // Where the line is inside the block.
    const float3 low = float3(-0.5, -0.5, bottomZ), high = float3(0.5, 0.5, topZ);
    float enter = -1e30, leave = 1e30;
    int enterBy = 2;
    bool enterLow = false;
    for (int axis = 0; axis < 3; ++axis) {
        if (abs(direction[axis]) < 1e-12) {
            if (origin[axis] < low[axis] || origin[axis] > high[axis]) return answer(0.0, -1000.0, 0.0, 0.0, kNothing);
            continue;
        }
        const float a = (low[axis] - origin[axis]) / direction[axis], b = (high[axis] - origin[axis]) / direction[axis];
        if (min(a, b) > enter) {
            enter = min(a, b);
            enterBy = axis;
            enterLow = a < b;
        }
        leave = min(leave, max(a, b));
    }
    if (leave <= max(enter, 0.0)) return answer(0.0, -1000.0, 0.0, 0.0, kNothing);

    float t = max(enter, 0.0);
    float3 p = inBlock(origin, direction, t);
    // The sea is level: where the line would come down to it is known, and nothing is looked for beyond.
    float last = leave;
    bool toSea = false;
    if (direction.z < 0.0) {
        const float sea = (seaZ - origin.z) / direction.z;
        if (sea < leave) {
            last = max(sea, t);
            toSea = true;
        }
    }
    if (enter > 0.0 && (enterBy != 2 || enterLow)) {
        // In through a side, or from underneath: the cut earth, or the cut water.
        const float ground = heightZ(p.xy, count);
        if (enterBy == 2 || p.z < ground || p.z < seaZ) {
            const bool earth = enterBy == 2 || p.z < ground;
            const float3 face = (enterBy == 0 ? float3(1.0, 0.0, 0.0) : enterBy == 1 ? float3(0.0, 1.0, 0.0) : float3(0.0, 0.0, 1.0)) *
                                (enterLow ? -1.0 : 1.0);
            const float light = 0.45 + 0.55 * saturate(dot(face, sun));
            return answer(toneBase + p.z * tonePerZ, p.z, light, 0.0, earth ? kEarthSide : kWaterSide);
        }
    }

    // Over the top of the land: step along until under it.
    const float stride = 0.6 / (1.0 + steep * length(direction.xy));
    float before = t;
    bool met = true;  // (out of steps, it is skimming the land: what is under it there is shown)
    [loop] for (int i = 0; i < kMarchSteps; ++i) {
        p = inBlock(origin, direction, t);
        const float rough = max(gridZ(p.xy), seaZ);
        float stepBy = 0.0;
        if (p.z - rough > band) {
            stepBy = (p.z - rough - band) * stride;
        } else {
            const float surface = max(heightZ(p.xy, count), seaZ);
            if (p.z <= surface) break;
            stepBy = (p.z - surface) * stride;
        }
        if (t >= last) {
            met = toSea;
            break;
        }
        before = t;
        t = min(t + max(stepBy, max(t * pixelAngle, 5e-4)), last);
    }
    if (!met) return answer(0.0, -1000.0, 0.0, 0.0, kNothing);
    float above = before, below = t;
    [loop] for (int j = 0; j < 8; ++j) {
        const float middle = 0.5 * (above + below);
        p = inBlock(origin, direction, middle);
        if (p.z <= max(heightZ(p.xy, count), seaZ))
            below = middle;
        else
            above = middle;
    }
    p = inBlock(origin, direction, below);
    const float2 here = heightAndExtra(p.xy, count);
    const float ground = here.x;
    const float tone = toneOf(ground, here.y);
    if (ground < seaZ) {
        // Water: level, lit as a level thing is, with the sun's glint and a sheen where it is seen along.
        const float3 surface = float3(p.xy, seaZ);
        const float reaching = sunReaching(surface);
        const float3 mirrored = float3(direction.xy, -direction.z);
        const float glint = 0.6 * pow(saturate(dot(mirrored, sun)), 400.0) * reaching;
        const float sheen = 0.1 * pow(1.0 - saturate(-direction.z), 4.0);
        // (Water keeps more of its brightness under a low sun than level ground would: it has the sky
        // to mirror. That leaves the shadows that fall across it something to darken.)
        return answer(tone, ground, sqrt(saturate(sun.z)) * (0.15 + 0.85 * reaching), glint + sheen, kWater);
    }
    // Land: which way it faces, from the heights a pixel's width to either side.
    const float e = max(below * pixelAngle, 2e-4);
    const float zx = heightZ(p.xy + float2(e, 0.0), count) - ground, zy = heightZ(p.xy + float2(0.0, e), count) - ground;
    const float3 facing = normalize(float3(-zx, -zy, e));
    const float light = saturate(dot(facing, sun)) * sunReaching(float3(p.xy, ground + 0.002));
    return answer(tone, ground, light, 0.0, kLand);
}

// ---- The map ----

float4 mapPixel(float4 position : SV_Position) : SV_Target {
    const float2 uv = planeOf(position.xy);
    const float2 here = heightAndExtra(uv, count);
    const float z = here.x;
#ifdef FIELD
    // For the tests: what the colour goes by, before land and sea are kept to their own halves.
    return float4(toneBase + z * tonePerZ + here.y, 1.0, 0.0, z < seaZ ? kWater : kLand);
#else
    const float tone = toneOf(z, here.y);
    if (z < seaZ) return answer(tone, z, 1.0, 0.0, kWater);
    const float e = planeHeight / frameSize.y;
    const float zx = heightZ(uv + float2(e, 0.0), count) - z, zy = heightZ(uv + float2(0.0, e), count) - z;
    const float3 facing = normalize(float3(-zx, -zy, e));
    return answer(tone, z, saturate(dot(facing, sun)), 0.0, kLand);
#endif
}

// ---- Clouds ----

float4 cloudsPixel(float4 position : SV_Position) : SV_Target {
    const float2 uv = planeOf(position.xy);
    const float2 here = heightAndExtra(uv, count);
    const float z = here.x;
    // The cloud goes by the height with the fine layers' extra, so that a small piece of the sky has
    // as much to it as the whole.
    const float lifted = z + here.y / tonePerZ;
    // How thick the cloud is here, and how much thicker it gets towards the sun: the side of a cloud
    // away from the sun is in its own shade.
    const float thick = saturate((lifted - coverZ) * perSoft);
    const float e = 6.0 * planeHeight / frameSize.y;
    const float2 sunward = normalize(sun.xy + float2(1e-6, 0.0));
    const float2 there = heightAndExtra(uv + sunward * e, count);
    const float rise = (there.x + there.y / tonePerZ - lifted) * perSoft / (e * part);
    const float light = clamp(0.93 - 0.01 * rise - 0.12 * thick, 0.5, 1.0);
    const float opacity = thick * thick * (3.0 - 2.0 * thick);
#ifdef FIELD
    return float4((lifted - coverZ) * perSoft, light, opacity, kSky);  // for the tests: how far into cloud, in thicknesses
#else
    return float4(skyTone, light, opacity, kSky);
#endif
}

// ---- The planet ----

static const float kGlobeRadius = 0.5;  // (kGlobeRadius of Heights.h)

float4 planetPixel(float4 position : SV_Position) : SV_Target {
    float3 origin, direction;
    sightOf(position.xy, origin, direction);
    const float along = dot(origin, direction);
    const float inside = along * along - (dot(origin, origin) - kGlobeRadius * kGlobeRadius);
    if (inside <= 0.0 || along >= 0.0) return answer(0.0, -1000.0, 0.0, 0.0, kNothing);
    const float t = -along - sqrt(inside);
    const float3 out_ = normalize(origin + direction * t);
    const float h = globeHeight(out_);
    const float day = dot(out_, sun);
    // The air: a pale edge to the lit side.
    const float edge = pow(1.0 - saturate(-dot(direction, out_)), 3.0);
    const float air = 0.4 * edge * saturate(day + 0.25);
    if (h < globeSea) {
        const float glint = pow(saturate(dot(reflect(direction, out_), sun)), 60.0) * 0.7;
        return answer(0.5 * (h - globeSea), h, saturate(day), glint + air, kWater);
    }
    // Land: the heights tilt the light. Two more heights, a pixel's width off along the surface.
    const float3 east = normalize(cross(abs(out_.z) < 0.9 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0), out_));
    const float3 north = cross(out_, east);
    const float e = max(t * pixelAngle / kGlobeRadius, 3e-4);
    const float he = globeHeight(normalize(out_ + east * e)) - h, hn = globeHeight(normalize(out_ + north * e)) - h;
    const float3 facing = normalize(out_ - bumpiness * (he * east + hn * north) / e);
    // Night falls where the globe itself is in the way, whichever way the ground faces.
    const float light = saturate(dot(facing, sun)) * smoothstep(-0.05, 0.12, day);
    // Snow comes lower towards the poles.
    const float tone = 0.5 * (h - globeSea) + 0.4 * pow(abs(out_.z), 8.0);
    return answer(tone, h, light, air, kLand);
}
