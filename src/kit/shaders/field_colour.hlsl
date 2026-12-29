// Turns a field of numbers into a picture by looking each number up in the palette.
// Changing the palette only needs this pass again, never the field itself.

Texture2D<float> uField : register(t0);
Texture2D<float4> uPalette : register(t1);
SamplerState uWrap : register(s0);

cbuffer Colour : register(b0) {
    float uDensity;  // how fast the palette is travelled: it repeats each time the square root of the value rises by 1 / uDensity
    float uOffset;   // where on the palette a value of 0 falls (0 to 1)
    float uSmoothness;  // 1: colours blend. 0: one flat colour for each whole step of the value.
    float uGroupSize;   // above 0: the value is group * uGroupSize + count (see FieldJob::colourGroupSize)
    float uGroupShift;  // how much further round the palette each group starts
    float uGroupFade;   // above 0: the colour loses half of what brightness it can lose each time the count rises by this
    float uRelief;      // above 0: the picture is lit from one side as if its numbers were heights, this strongly (up to 1)
    float uReach;       // how many pixels across the blocks of a rough picture are (1: the picture holds none)
    float3 uLight;      // which way the light comes from: across, up the picture, and out of it towards the eye
    float uSteepness;   // the whole picture's height in pixels, times how steep a loop of the palette is taken to be
    float2 uSize;       // the field's size in pixels
    float2 uSpare;
};

// What a pixel's number says of it: which group it is in (-1: no number, the black inside), and
// how far along the palette it is within its group, which is its height when the picture is lit.
struct Reading {
    float group;
    float shift;  // how much further round the palette its group starts
    float along;
    float count;
};
Reading reading(float2 at) {
    Reading r;
    float value = uField.Load(int3(at, 0));
    r.group = value < 0.0 ? -1.0 : 0.0;
    r.shift = 0.0;
    if (uGroupSize > 0.0 && value >= 0.0) {
        float group = floor(value / uGroupSize);
        value -= group * uGroupSize;
        r.group = group;
        r.shift = group * uGroupShift;
    }
    if (uSmoothness < 1.0) {
        // Bands: the value climbs from one whole number to the next over only part of each step, and
        // stays level for the rest. At 0 it is a staircase.
        float whole = floor(value);
        value = whole + saturate((value - whole - 0.5) / max(uSmoothness, 0.0001) + 0.5);
    }
    r.count = value;
    // The palette is travelled by the square root of the value. Going by the value itself, the bands
    // crowd into noise at depth, where values run into the thousands; going by its logarithm, a deep
    // view uses so little of the palette that it comes out one colour. The square root sits between.
    r.along = sqrt(value) * uDensity;  // (not asked of a pixel with no number)
    return r;
}

// How many pixels apart heights are compared at a pixel. In a rough picture, which lies in
// blocks, a block apart: within a block there is no slope to find. But a piece of it already
// drawn sharp is compared pixel to pixel, as the finished picture will be, so that the light
// on it does not change when the rest is done. A pixel is taken to be in a block still rough
// if the block's two far corners hold its very number. (So does a level stretch of a sharp
// piece, where it makes no odds.)
float reachAt(float2 at) {
    if (uReach <= 1.0) return 1.0;
    float2 first = floor(at / uReach) * uReach, last = min(first + uReach - 1.0, uSize - 1.0);
    float mine = uField.Load(int3(at, 0));
    return uField.Load(int3(first, 0)) == mine && uField.Load(int3(last, 0)) == mine ? uReach : 1.0;
}

// How fast the height rises from one side of a pixel to the other, one way across the field
// (`way` is one pixel across or one pixel down), compared `reach` pixels apart. A neighbour off
// the field's edge, or with no number, or in another group, is not asked: the pixel itself
// stands in for it.
float rise(float2 at, float2 way, Reading here, float reach) {
    float2 ahead = at + way * reach, behind = at - way * reach;
    float span = 0.0, risen = 0.0;
    if (all(ahead >= 0.0) && all(ahead < uSize)) {
        Reading r = reading(ahead);
        if (r.group == here.group) {
            risen += r.along - here.along;
            span += reach;
        }
    }
    if (all(behind >= 0.0) && all(behind < uSize)) {
        Reading r = reading(behind);
        if (r.group == here.group) {
            risen += here.along - r.along;
            span += reach;
        }
    }
    return span > 0.0 ? risen / span : 0.0;
}

float4 main(float4 position : SV_Position) : SV_Target {
    Reading here = reading(position.xy);
    if (here.group < 0.0) return float4(0.0, 0.0, 0.0, 1.0);
    float t = here.along + uOffset + here.shift;
    float3 colour = uPalette.SampleLevel(uWrap, float2(t, 0.5), 0).rgb;
    if (uGroupFade > 0.0) colour *= 0.1 + 0.9 * exp2(-here.count / uGroupFade);
    if (uRelief > 0.0) {
        // The surface's slope, as the whole picture has it (so that a poster's tiles, and a picture
        // drawn larger to be averaged down, are lit as the window's is), and from it which way the
        // surface faces. How much light a slope catches is taken as a share of what flat ground
        // catches, so that flat ground is as bright as it would be unlit: a slope that catches
        // less is darkened, one that catches more is lifted towards white. (A light low over the
        // picture gives flat ground little, so the least slope towards it catches several times
        // as much; under a light overhead no slope catches much more, and the steep ones less.)
        float reach = reachAt(position.xy);
        float2 slope = float2(rise(position.xy, float2(1.0, 0.0), here, reach), -rise(position.xy, float2(0.0, 1.0), here, reach)) * uSteepness;
        float3 facing = normalize(float3(-slope, 1.0));
        float share = max(dot(facing, uLight), 0.0) / uLight.z;
        if (share < 1.0)
            colour *= 1.0 - uRelief * (1.0 - share);
        else
            colour += (1.0 - colour) * uRelief * saturate((share - 1.0) * 1.2);
    }
    return float4(colour, 1.0);
}
