// The bifurcation diagram's runs. There is a column of runs for every pixel across the picture,
// each a number x being fed back into the rule with that column's setting of the rule's own
// number; this moves every run on by one go. The runs are kept in double precision, as two
// whole numbers a run, so that the picture can be looked into deeply. The sums are Maps.h's,
// which the tests compare this with.
cbuffer Rule : register(b0) {
    double left;       // the rule's number at the left edge of the whole picture
    double perColumn;  // and how much more it is a pixel further right
    double seedLow;    // runs start between this...
    double seedSpan;   // ...and this much above it
    double least;      // outside these the rule is not followed
    double most;
    double nudge;  // how far a run is jogged when the view has just moved
    double perRow;  // 1 / how many runs a column has
    uint map;
    // 0: one go. 1: every run is started off afresh. 2: one go, the first since the view moved:
    // runs that had flown away are started afresh, and the rest are jogged a very little, so that
    // none sits for ever on a value it has been left balanced on.
    uint mode;
    uint turn;
    uint firstColumn;  // which column of the whole picture this one's first is (a saved picture is made in tiles)
};

// A run: x (its two halves), the total so far of log |slope| along it (a float's bits), nothing.
Texture2D<uint4> before : register(t0);

static const double kAway = 1e6L;

// A well-mixed whole number from a counter.
uint mixed(uint n) {
    n ^= n >> 16;
    n *= 0x7feb352dU;
    n ^= n >> 15;
    n *= 0x846ca68bU;
    n ^= n >> 16;
    return n;
}

// A number from 0 up to 1 from a whole one: 24 bits of it, which a float holds exactly.
double share(uint n) {
    return double(float(n >> 8) * (1.0 / 16777216.0));
}

// sin(pi x) for x from 0 to 1: there is no sine in double precision here, so it is a sum of powers.
double sinPi(double x) {
    const double u = (x - 0.5L) * 3.14159265358979323846L, w = u * u;
    double sum = 1.6117375710961184e-24L;
    sum = sum * w - 8.896791392450574e-22L;
    sum = sum * w + 4.110317623312165e-19L;
    sum = sum * w - 1.5619206968586225e-16L;
    sum = sum * w + 4.779477332387385e-14L;
    sum = sum * w - 1.1470745597729725e-11L;
    sum = sum * w + 2.08767569878681e-09L;
    sum = sum * w - 2.755731922398589e-07L;
    sum = sum * w + 2.48015873015873e-05L;
    sum = sum * w - 0.001388888888888889L;
    sum = sum * w + 0.041666666666666664L;
    sum = sum * w - 0.5L;
    return sum * w + 1.0L;
}

double applied(double p, double x) {
    double next = p * x * (1.0L - x);
    if (map == 1U) next = p * sinPi(x);
    if (map == 2U) next = x < 0.5L ? p * x : p * (1.0L - x);
    if (map == 3U) next = x * x + p;
    if (map == 4U) next = p * x * (1.0L - x * x);
    return next;
}

// How steep the rule is at x. (Single precision is plenty: it is only for the colours.)
float steepness(float p, float x) {
    if (map == 1U) return p * 3.14159265 * cos(3.14159265 * x);
    if (map == 2U) return x < 0.5 ? p : -p;
    if (map == 3U) return 2.0 * x;
    if (map == 4U) return p * (1.0 - 3.0 * x * x);
    return p * (1.0 - 2.0 * x);
}

uint4 main(float4 position : SV_Position) : SV_Target {
    const uint2 at = uint2(position.xy);
    // Each row of runs is a little way across its pixel, a different way for each row, so that
    // a pixel shows the whole of its width and not one line down its middle.
    // (A whole number goes by way of a float: turning one straight into a double is not in every card.)
    // A run goes by its column in the whole picture, so that a tile's runs are the very ones the
    // whole picture would have had there.
    const uint column = at.x + firstColumn;
    const double p = left + (double(float(column)) + share(mixed(at.y * 2U + 1U))) * perColumn;
    const uint index = mixed(column) ^ (at.y * 0x9e3779b9U);
    // (A column's runs start evenly spread between the two ends, each anywhere in its own slice:
    // where a rule has two answers, as near as may be half the runs find each.)
    const double start = seedLow + seedSpan * (double(float(at.y)) + share(mixed(index * 2U + 7U))) * perRow;
    uint low, high;
    if (mode == 1U) {
        asuint(start, low, high);
        return uint4(low, high, asuint(0.0), 0U);
    }
    const uint4 was = before.Load(int3(at, 0));
    double x = asdouble(was.x, was.y);
    float before0 = asfloat(was.z);
    if (mode == 2U) {
        if (abs(x) < kAway)
            x = x + nudge * (share(mixed(index * 2U + 11U + turn * 0x9e3779b9U)) - 0.5L);
        else
            x = start;
        before0 = 0.0;
    }
    const float total = before0 + max(log(max(abs(steepness(float(p), float(x))), 1e-30)), -30.0);
    double next = kAway;
    if (p >= least && p <= most && abs(x) < kAway) next = applied(p, x);
    if (!(abs(next) < kAway)) next = kAway;
    asuint(next, low, high);
    return uint4(low, high, asuint(total), 0U);
}
