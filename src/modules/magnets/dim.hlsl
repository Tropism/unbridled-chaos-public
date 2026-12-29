// Darkens the whole picture by a share: the map, kept behind the pendulums but out of their way.
// (Drawn with Gpu::drawLaidOver: the first colour is what to add, the second the share hidden.)

cbuffer Dim : register(b0) {
    float hidden;  // the share of the picture's light taken away, 0 to 1
    float3 spare;
};

float4 wholeVertex(uint id : SV_VertexID) : SV_Position {
    return float4(float((id << 1) & 2U) * 2.0 - 1.0, 1.0 - float(id & 2U) * 2.0, 0.0, 1.0);
}

struct Laid {
    float4 light : SV_Target0;
    float4 hides : SV_Target1;
};

Laid dimPixel(float4 position : SV_Position) {
    Laid laid;
    // A little of the table's own colour comes back, so that no map at all is not a black window.
    laid.light = float4(float3(0.035, 0.04, 0.055) * hidden, 0.0);
    laid.hides = float4(hidden, hidden, hidden, 0.0);
    return laid;
}
