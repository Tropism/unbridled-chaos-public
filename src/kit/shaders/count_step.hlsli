// What a shader that moves a CountCanvas's points on is given, beyond its own rule (which is its
// constant buffer b0). See kit/CountCanvas.h.
//
// The points are kept as a square picture, one point a pixel: where it is (x, y), a number from 0 up
// that the picture can be coloured by (z; how far it has just jumped, say), and one more that is the
// rule's own to use (w). The shader is run once for every point: it reads the point as it was from
// `before` and returns it as it is after one more go of the rule. When `seeding` is 1 there is
// nothing to read: it returns the place the point starts from.
cbuffer CountStep : register(b1) {
    uint seeding;  // 1: put the points at their starting places; 0: move them on
    uint turn;     // how many goes there have been: for a rule that throws dice, so that each go's throws are new
    uint side;     // the points are a square this many a side
    uint countSpare;
};

Texture2D<float4> before : register(t0);
