// The Lyapunov fractal's field: for each point (a, b), how fast the logistic map's runs pull
// together or fly apart when its number is a and b by turns. The same sums as Exponent.h.

#include "kit/shaders/field_view.hlsli"

cbuffer Lyapunov : register(b1) {
    uint uLength;   // how many letters the sequence has
    uint uPattern;  // bit i set: the i-th letter is B
    int uWarm;      // goes before measuring
    int uGoes;      // goes measured
};

static const float kAway = 1e6;
static const float kLeast = 1e-9;
static const float kPerUnit = 100.0;
static const float kGroup = 1000.0;
static const float kMostSize = 2.5;

float main(float4 position : SV_Position) : SV_Target {
    const real2 p = fieldPoint(position);
    const real middle = 0.5;
    real x = 0.5;
    float sum = 0.0;
    // (The stretches of four goes are multiplied together and one logarithm taken of the lot: a
    // quarter of the logarithms. Four of the least stretch counted still fit in a float.)
    float stretch = 1.0;
    uint letter = 0;
    const int total = uWarm + uGoes;
    bool away = false;
    [loop] for (int i = 0; i < total; ++i) {
        const real r = (uPattern >> letter) & 1u ? p.y : p.x;
        // How far x is from the middle, where the hump's top is. The stretch, r (1 - 2x), is
        // twice that times r; only the difference has to be taken in double precision (close
        // to the middle it is all there is of the stretch), the rest is single precision's.
        const real fromMiddle = middle - x;
        const float gap = (float)fromMiddle;
        if (i >= uWarm) {
            stretch *= max(abs(2.0 * gap * (float)r), kLeast);
            if ((i & 3) == 3) {
                sum += log(stretch);
                stretch = 1.0;
            }
        }
        // (1 - x is the middle, and that again.)
        x = r * x * (fromMiddle + middle);
        if (!(abs((float)x) < kAway)) {
            away = true;
            break;
        }
        letter = letter + 1 == uLength ? 0 : letter + 1;
    }
    if (away) return -1.0;
    sum += log(stretch);
    const float exponent = sum / max(uGoes, 1);
    const float size = min(abs(exponent), kMostSize) * kPerUnit;
    return exponent < 0.0 ? size : kGroup + size;
}
