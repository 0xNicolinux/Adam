// A neblina: o ar à frente da câmera dividido em caixinhas, cada uma com a luz que espalha.
#ifndef MIST
#define MIST
#include "render/shaders/scene.slang"

// Iguais em render/mist.hpp. As fatias vão lado a lado na imagem.
static const uint3 mistSize = uint3(128, 72, 48);
static const uint2 mistTiles = uint2(8, 6);

// A que distância da câmera, em metros, fica uma fatia, de 0 a 1.
float mistAhead(Mist* mist, float share) {
    if (mist.curve <= 0) return lerp(mist.near, mist.far, share);
    return mist.near + (mist.far - mist.near) * (exp2(share * mist.curve) - 1) / (exp2(mist.curve) - 1);
}
float mistShare(Mist* mist, float ahead) {
    const float t = (ahead - mist.near) / (mist.far - mist.near);
    if (mist.curve <= 0) return t;
    return log2(1 + max(t, 0) * (exp2(mist.curve) - 1)) / mist.curve;
}

// Lê a imagem das fatias. share vai de 0 a 1; middle diz se o valor é do meio de cada fatia ou do fim dela.
float4 mistRead(uint image, float2 uv, float share, bool middle) {
    const float deep = share * float(mistSize.z) - (middle ? 0.5 : 1);
    const float2 one = float2(mistSize.xy);
    const float2 inside = clamp(uv * one, 0.5, one - 0.5);
    const float2 whole = one * float2(mistTiles);
    const float low = clamp(floor(deep), 0, float(mistSize.z - 1)), high = min(low + 1, float(mistSize.z - 1));
    const float4 a = textures[image].SampleLevel(smooth, (float2(uint(low) % mistTiles.x, uint(low) / mistTiles.x) * one + inside) / whole, 0);
    const float4 b = textures[image].SampleLevel(smooth, (float2(uint(high) % mistTiles.x, uint(high) / mistTiles.x) * one + inside) / whole, 0);
    if (!middle && deep < 0) return lerp(float4(0, 0, 0, 1), a, saturate(deep + 1));
    return lerp(a, b, saturate(deep - low));
}

// A luz que a neblina soma até uma distância e, no alfa, quanto do que está lá passa por ela.
float4 mistUntil(Frame* frame, float2 uv, float ahead) {
    Mist* mist = frame.mist;
    return mistRead(mist.summed, uv, saturate(mistShare(mist, ahead)), false);
}

// Um transparente visto através da neblina: a luz dela entra na parte que ele cobre.
float3 throughMist(Frame* frame, float3 color, float cover, float2 pixel, float ahead) {
    if (frame.misty == 0) return color;
    const float4 air = mistUntil(frame, pixel / sizeOf(frame.depth), ahead);
    return color * air.a + air.rgb * cover;
}

#endif
