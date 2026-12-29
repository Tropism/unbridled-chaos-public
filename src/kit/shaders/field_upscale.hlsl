// Spreads a rough, low-resolution field over the full-resolution one, so there is a whole picture to
// show while the sharp version is drawn over it piece by piece.

Texture2D<float> uDraft : register(t0);

cbuffer Upscale : register(b0) {
    float uDivisor;  // how many full-resolution pixels across one draft pixel is
    float3 uSpare;
};

float main(float4 position : SV_Position) : SV_Target {
    return uDraft.Load(int3(position.xy / uDivisor, 0));
}
