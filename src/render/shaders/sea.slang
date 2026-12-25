// O que a água faz com a luz que a atravessa.
#ifndef SEA
#define SEA
#include "render/shaders/light.slang"
#include "render/shaders/noise.slang"

// Quanto de cada cor sobra depois de alguns metros. O vermelho some primeiro.
float3 clearance(Water* water, float meters) {
    const float3 color = water.shallow;
    const float3 loss = 1.05 - color / max(max(color.r, color.g), max(color.b, 1e-3));
    return exp(-loss * (meters / max(water.clarity, 0.01)));
}

// As linhas de luz que as ondulações desenham no fundo.
float caustics(float2 p, float time) {
    const float2 bend = float2(bumps(float3(p * 0.45, time * 0.3)).x, bumps(float3(p.yx * 0.45, time * 0.3 + 9)).x);
    const float2 a = cells(p * 0.5 + bend * 1.6, time * 0.8);
    const float2 b = cells(p * 0.83 - bend * 1.3 + 3.7, time);
    const float line = pow(saturate(1 - (a.y - a.x) * 1.5), 4) + pow(saturate(1 - (b.y - b.x) * 1.5), 4) * 0.6;
    return 0.8 + line * 0.75;
}

// A luz de quem está debaixo d'água. Fora dela, 1.
float3 throughWater(Frame* frame, float3 at) {
    Water* water = frame.water;
    const float3 p = water.sun.matrix.apply(at).xyz;
    if (any(abs(p.xy) > 1)) return at.y < 0 ? clearance(water, -at.y * 1.2) : 1;
    const float top = textures[water.shadow].SampleLevel(smooth, float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5), 0).r;
    float meters = max(top - p.z, 0) * water.sun.texel.y;
    if (meters < 0.02) return 1;
    // Dentro do tubo só há a espessura do lábio no caminho; o resto é ar.
    if (at.y > water.at.y - 0.4) meters = min(meters, 0.6);
    const float wavy = at.y < water.at.y - 0.4 ? caustics(at.xz + frame.sunFrom.xz * at.y, frame.time) : 1;
    return clearance(water, meters) * lerp(1, wavy, saturate(meters));
}

#endif
