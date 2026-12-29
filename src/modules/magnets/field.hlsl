// Magnets and a pendulum: for each pixel, a bob is let go at rest from that place on the table and
// followed until a hollow has caught it: until friction has left it too little energy to get over
// any pass out of the hollow it is in. The value is hollow * 1024 + how long that took. (A bob still
// loose when the time runs out is given to the resting place it is nearest.) The same calculation
// as fieldValue in Pendulum.h; the tests check that the two agree.

#include "kit/shaders/field_view.hlsli"

cbuffer Magnets : register(b1) {
    float4 uMagnets[8];  // x, y, pull (below 0: it pushes), unused
    float4 uRests[12];   // each place a bob can come to rest: x, y, its hollow's rim, its reach squared
    float4 uRestsMore[12];  // one over how far the rim is above the hollow's bottom; unused
    uint uMagnetCount;
    uint uRestCount;
    uint uSteps;       // the most steps to follow a bob for
    float uDt;         // the time step
    float uHeight2;    // the bob's height above the magnets, squared
    float uSpring;     // the pull back to the middle, for each unit of distance
    float uFriction;
    float uHighestRim; // a bob with more energy than this is caught by nothing yet
    float uTimeScale;  // the value's time is the bob's own time multiplied by this
    float3 uSpare;
};

static const float kGroup = 1024.0;

// One over the square root.
real oneOverRoot(real d2) {
#ifdef UC_DOUBLE
    // Double precision has no square root on the card: start from the single-precision answer and
    // sharpen it twice, which doubles its good digits each time.
    real r = (real)(1.0 / sqrt((float)d2));
    r = r * (1.5 - 0.5 * d2 * r * r);
    r = r * (1.5 - 0.5 * d2 * r * r);
    return r;
#else
    return 1.0 / sqrt(d2);
#endif
}

// The pull on a bob at (x, y), friction left out, and how high up the hill it is there.
void pullAt(real x, real y, out real ax, out real ay, out real hill) {
    real spring = (real)uSpring, h2 = (real)uHeight2;
    ax = -spring * x;
    ay = -spring * y;
    hill = 0.5 * spring * (x * x + y * y);
    for (uint i = 0; i < uMagnetCount; i++) {
        real dx = (real)uMagnets[i].x - x, dy = (real)uMagnets[i].y - y, pull = (real)uMagnets[i].z;
        real inverse = oneOverRoot(dx * dx + dy * dy + h2);
        real cubed = pull * inverse * inverse * inverse;
        ax += dx * cubed;
        ay += dy * cubed;
        hill -= pull * inverse;
    }
}

// How near a bob is to being caught by hollow i: below 0, it is caught. Its energy must be under
// the rim and it must be within reach of the bottom; this is whichever is further from holding.
real looseness(uint i, real x, real y, real energy) {
    real dx = x - (real)uRests[i].x, dy = y - (real)uRests[i].y, reach2 = (real)uRests[i].w;
    return max((energy - (real)uRests[i].z) * (real)uRestsMore[i].x, (dx * dx + dy * dy - reach2) / reach2);
}

// The hollow that has caught the bob, or -1.
int caughtBy(real x, real y, real energy) {
    if (!(energy < (real)uHighestRim)) return -1;
    for (uint i = 0; i < uRestCount; i++)
        if (looseness(i, x, y, energy) < 0.0) return (int)i;
    return -1;
}

float main(float4 position : SV_Position) : SV_Target {
    real2 p = fieldPoint(position);
    real x = p.x, y = p.y, vx = 0.0, vy = 0.0, ax, ay, hill;
    pullAt(x, y, ax, ay, hill);
    real dt = (real)uDt, halfStep = 0.5 * dt, f = (real)uFriction;
    real eased = 1.0 / (1.0 + halfStep * f);
    real energy = hill, beforeX = x, beforeY = y, beforeEnergy = hill;
    int hollow = caughtBy(x, y, energy);
    uint n = 0;
    if (hollow < 0) {
        [loop] for (n = 0; n < uSteps; n++) {
            beforeX = x;
            beforeY = y;
            beforeEnergy = energy;
            // Half the push, the whole move, the other half of the push from the new place.
            real hx = vx + halfStep * (ax - f * vx), hy = vy + halfStep * (ay - f * vy);
            x += dt * hx;
            y += dt * hy;
            pullAt(x, y, ax, ay, hill);
            vx = (hx + halfStep * ax) * eased;
            vy = (hy + halfStep * ay) * eased;
            energy = 0.5 * (vx * vx + vy * vy) + hill;
            hollow = caughtBy(x, y, energy);
            if (hollow >= 0) break;
        }
    }
    if (hollow < 0) {
        // Still loose when the time ran out: the resting place it is nearest.
        uint best = 0;
        real least = 0.0;
        for (uint i = 0; i < uRestCount; i++) {
            real dx = x - (real)uRests[i].x, dy = y - (real)uRests[i].y, d2 = dx * dx + dy * dy;
            if (i == 0 || d2 < least) {
                least = d2;
                best = i;
            }
        }
        return (float)best * kGroup + min((float)uSteps * uDt * uTimeScale, kGroup - 1.0);
    }

    // The moment within the last step at which it was caught.
    real was = looseness((uint)hollow, beforeX, beforeY, beforeEnergy), now = looseness((uint)hollow, x, y, energy);
    float part = 0.0;
    if (was > now) part = saturate((float)(was / (was - now)));
    float time = min(((float)n + part) * uDt * uTimeScale, kGroup - 1.0);
    return (float)hollow * kGroup + time;
}
