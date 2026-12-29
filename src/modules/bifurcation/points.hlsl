// Throws every run of the bifurcation diagram at the picture: each adds one to the count of the
// pixel its value is in, in its own column, and its measure of order or chaos to that pixel's
// total, for colouring by.
cbuffer View : register(b0) {
    double valueMiddle;  // the value at the picture's middle height
    double perValue;     // one unit of value is this much of half the picture's height
    uint columns;        // the runs are this many across (one column a pixel)...
    uint rows;           // ...and this many to a column
    float perTurn;       // 1 / how many goes the runs have had
    float spare;
};

Texture2D<uint4> runs : register(t0);

struct Landed {
    float4 position : SV_Position;
    float tag : TEXCOORD0;
};

Landed vertex(uint id : SV_VertexID) {
    const uint column = id % columns, row = id / columns;
    const uint4 run = runs.Load(int3(column, row, 0));
    const double up = (asdouble(run.x, run.y) - valueMiddle) * perValue;
    Landed landed;
    // (Anything far outside the picture is put just outside it, where a float can hold it.)
    landed.position = float4((float(column) + 0.5) / float(columns) * 2.0 - 1.0, abs(up) < 4.0L ? float(up) : 4.0, 0.5, 1.0);
    // The Lyapunov exponent so far, from -0.7 (settles quickly) to 0.7 (chaos), as 0 to 1.
    landed.tag = saturate(0.5 + asfloat(run.z) * perTurn / 1.4);
    return landed;
}

float4 pixel(Landed landed) : SV_Target {
    return float4(1.0, landed.tag, 0.0, 0.0);
}
