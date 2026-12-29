// The Buddhabrot's runs, for kit/CountCanvas, which keeps a million points and counts where they
// land. Each point is one run of z squared plus c: every go moves it on by one, and when its run
// is over it picks a new c and starts again. Orbits.h has the same sums for the processor.
//
// What a point keeps (count_step.hlsli): where its run is now (x, y: as shown, so turned if the
// picture is); how many places its run has in all, with the number of the try that found it as
// sixty-fourths (z); and the go at which the run ends (w: only its last 22 binary digits, which
// a float holds exactly however many goes there have been, and which are enough, since no run
// is as long as that). Its c is not kept: it is made again
// each go from the point's own number, the go its run began (the end less the length) and the
// try, which is all that went into picking it.
//
// A point with no run is put nowhere near the picture, with a length of 0; its last number is
// then 0 if it has never had a run, and 1 if it has.
#include "kit/shaders/count_step.hlsli"

cbuffer Rule : register(b0) {
    uint longest;    // a run of more places than this counts as never flying away
    uint shortest;   // runs of fewer places than this are not shown
    uint stays;      // 1: show the runs that never fly away, and not those that do
    uint upright;    // 1: the picture is turned a quarter, so that the set's long axis stands up
    uint budget;     // about how many goes of the rule a point may spend on finding a run, each go
    uint spare0;
    uint spare1;
    uint spare2;
};

static const float kBox = 3.0, kWhole = 2.0, kFar2 = 100.0;
static const uint kTries = 64;
// Added to the go a run began before it is used, since a run placed part of the way along began
// before the first go of all.
static const uint kBefore = 8192;
static const float kNowhere = 1.0e30;
// The go a run ends at is kept as its remainder by this.
static const uint kRound = 4194304;

// A well-mixed whole number from a counter.
uint mixed(uint n) {
    n ^= n >> 16;
    n *= 0x7feb352dU;
    n ^= n >> 15;
    n *= 0x846ca68bU;
    n ^= n >> 16;
    return n;
}

// A number from 0 up to but not 1.
float unit(uint n) {
    return (n >> 8) * (1.0 / 16777216.0);
}

// One go: z squared plus c. (Worked out exactly as written, so that a run gone over again is the
// same run.)
float2 moved(float2 z, float2 c) {
    precise float2 next = float2((z.x * z.x - z.y * z.y) + c.x, (2.0 * z.x * z.y) + c.y);
    return next;
}

// The c that this point's try picks, for a run beginning at this go; and a throw of the dice
// that goes with it.
float2 picked(uint index, uint began, uint tries, out float dice) {
    // The two halves of c are mixed separately, each from the point, the go and the try in its
    // own way. (Mixed side by side from one seed and the next, they kept step with each other,
    // and the picture was ruled with fine lines. Mixed one from the other, there were only as
    // many different c as one whole number has values: a long count went over the same runs
    // again and again.)
    const uint key = began * 64u + tries;
    const uint first = mixed(index * 0x9e3779b9U + mixed(key + 1u));
    const uint second = mixed((index ^ 0x5bd1e995U) * 0x85ebca6bU + mixed(key ^ 0x27d4eb2fU) + 0x165667b1U);
    dice = unit(mixed((first ^ (second >> 7)) + 0x02e5be93U));
    precise float2 c = (float2(unit(first), unit(second)) * 2.0 - 1.0) * kBox;
    return c;
}

float shareUsed(float2 c) {
    const float t = saturate((kBox - length(c)) / (kBox - kWhole));
    return t * t * (3.0 - 2.0 * t);
}

bool inTheBody(float2 c) {
    const float q = (c.x - 0.25) * (c.x - 0.25) + c.y * c.y;
    if (q * (q + (c.x - 0.25)) <= 0.25 * c.y * c.y) return true;
    return (c.x + 1.0) * (c.x + 1.0) + c.y * c.y <= 0.0625;
}

// Where a place in the run is shown, and back.
float2 shown(float2 z) {
    return upright != 0 ? float2(z.y, -z.x) : z;
}
float2 unshown(float2 p) {
    return upright != 0 ? float2(-p.y, p.x) : p;
}

float4 main(float4 position : SV_Position) : SV_Target {
    const uint2 at = uint2(position.xy);
    const uint index = at.y * side + at.x;
    if (seeding != 0) return float4(kNowhere, kNowhere, 0.0, 0.0);
    const float4 was = before.Load(int3(at, 0));
    const uint places = (uint)was.z;
    // How many goes its run has left.
    const uint left = ((uint)was.w - turn) & (kRound - 1u);
    if (places >= 1 && left >= 1 && left <= places) {
        // Its run goes on.
        const uint tries = (uint)round((was.z - places) * 64.0);
        float dice;
        const float2 c = picked(index, turn + left + kBefore - places, tries, dice);
        return float4(shown(moved(unshown(was.xy), c)), was.z, was.w);
    }
    // Its run is over, or it has none: find another. A c is picked and tried, and another, until
    // one gives a run of the kind wanted or this go's allowance is spent.
    //
    // A point's first run of all, whenever it finds it, is started part of the way along:
    // `ahead` places in, if it has that many. Longer runs are the likelier to pass, by as
    // much as they are longer, and so the points start out as they would be found after a long
    // time: each somewhere in a run, the long runs holding more of the points. Started all
    // together from their first places, a picture counted for fewer goes than the longest runs
    // last would be a picture of beginnings. (Only the first: every run after it starts from its
    // first place, or the long runs would have more than their share.)
    const bool first = places == 0 && was.w == 0.0;
    uint spent = 0;
    [loop] for (uint tries = 0; tries < kTries && spent < budget; ++tries) {
        uint ahead = 0;
        if (first) ahead = mixed(index * 0x85ebca6bU + turn * 64u + tries + 0x51ed27U) % max(longest, 1u);
        const uint began = turn + kBefore - ahead;
        float dice;
        const float2 c = picked(index, began, tries, dice);
        spent += 1;
        if (dice >= shareUsed(c)) continue;
        uint found = 0;  // how many places its run has, if it is of the kind wanted
        if (inTheBody(c)) {
            if (stays != 0) found = longest;
        } else {
            float2 z = c;
            uint n = 1;
            bool flown = false;
            // (A run that comes back to exactly where it was is going round, and will never
            // fly: it need not be followed to the end to know it stays. `old` is where the run
            // was a while ago, a while that doubles each time it runs out.)
            float2 old = c;
            uint since = 0, lap = 8;
            [loop] for (; n <= longest; ++n) {
                z = moved(z, c);
                precise float away = z.x * z.x + z.y * z.y;
                if (away > kFar2) {
                    flown = true;
                    break;
                }
                if (z.x == old.x && z.y == old.y) break;
                if (++since == lap) {
                    old = z;
                    since = 0;
                    lap *= 2;
                }
            }
            spent += min(n, longest);
            if (stays != 0)
                found = flown ? 0 : longest;
            else
                found = flown && n >= shortest && n <= longest ? n : 0;
        }
        if (found <= ahead) continue;
        float2 z = c;
        [loop] for (uint i = 0; i < ahead; ++i) z = moved(z, c);
        return float4(shown(z), found + tries / 64.0, (turn + found - ahead) & (kRound - 1u));
    }
    return float4(kNowhere, kNowhere, 0.0, first ? 0.0 : 1.0);
}
