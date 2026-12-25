// A luz que chega a um ponto, já descontada a sombra.
#ifndef LIGHT
#define LIGHT
#include "render/shaders/scene.slang"

// Quanto da luz chega: 0 na sombra, 1 fora dela. A borda é a média de 25 leituras.
float lit(uint atlas, ShadowView view, float3 at, float3 normal) {
    const float w = view.matrix.apply(at).w;
    // Afasta o ponto da superfície, para ela não fazer sombra em si mesma. A leitura mais distante das 25
    // está a 4,2 pontos, na diagonal.
    const float4 clip = view.matrix.apply(at + normal * (view.texel.x * w * 4.5));
    if (clip.w <= 0) return 1;
    const float3 p = clip.xyz / clip.w;
    if (any(abs(p.xy) > 1) || p.z <= 0 || p.z >= 1) return 1;
    uint width, height;
    textures[atlas].GetDimensions(width, height);
    const float2 step = 1.0 / float2(width, height);
    const float2 low = view.tile.xy + step * 0.5;
    const float2 high = view.tile.xy + view.tile.zw - step * 0.5;
    const float2 center = view.tile.xy + float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5) * view.tile.zw;
    float sum = 0;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            const float2 uv = clamp(center + float2(x, y) * step, low, high);
            sum += textures[atlas].SampleCmpLevelZero(shadow, uv, p.z);
        }
    }
    return sum / 25;
}

uint faceOf(float3 d) {
    const float3 a = abs(d);
    if (a.x >= a.y && a.x >= a.z) return d.x > 0 ? 0 : 1;
    if (a.y >= a.z) return d.y > 0 ? 2 : 3;
    return d.z > 0 ? 4 : 5;
}

float3 fromLamp(Frame* frame, Lamp lamp, float3 at, float3 normal) {
    const float3 path = lamp.at - at;
    const float far = length(path);
    const float facing = dot(normal, path / max(far, 1e-4));
    if (far >= lamp.reach || facing <= 0) return 0;
    // Cai com o quadrado da distância e chega a zero no alcance, sem degrau.
    const float edge = saturate(1 - pow(far / lamp.reach, 4));
    const float fall = edge * edge / (far * far + 0.05);
    const ShadowView view = frame.views[lamp.firstView + faceOf(-path)];
    return lamp.light * (facing * fall * lit(frame.atlas, view, at, normal));
}

#endif
