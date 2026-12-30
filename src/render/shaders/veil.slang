// O que as passadas de transparentes leem do que já foi desenhado.
#ifndef VEIL
#define VEIL
#include "render/shaders/scene.slang"

// Quantos metros à frente da câmera está o que já aparece neste ponto da tela.
float sceneAhead(Frame* frame, float2 pixel) {
    const float depth = textures[frame.depth].Load(int3(int2(pixel), 0)).r;
    return depth > 0 ? frame.ahead(depth) : 1e9;
}

// Os transparentes que uma água cobre: onde estão, neste ponto da tela, e quanto escondem do que vem atrás. Sem
// eles, 0. A água tinge cada coisa pela fundura dela.
struct Sunken {
    float3 at;
    float cover;
};
Sunken sunkenAt(Frame* frame, uint veiled, float2 uv) {
    if (veiled == 0) return { float3(0), 0 };
    const float2 sum = textures[veiled].SampleLevel(crisp, uv, 0).xy;
    if (sum.y < 0.01) return { float3(0), 0 };
    const float2 screen = float2(uv.x * 2 - 1, 1 - uv.y * 2), straight = screen - frame.jitter;
    const float3 from = frame.eye.w > 0 ? frame.eye.xyz : frame.eye.xyz + frame.right.xyz * straight.x + frame.up.xyz * straight.y;
    return { from + frame.ray(screen) * (sum.x / sum.y), saturate(sum.y) };
}

// O que um transparente desenha, e a que distância está, para o desfoque de lente saber.
struct Veiled {
    float4 light : SV_Target0;
    float4 ahead : SV_Target1;  // a distância e o quanto ela conta, somadas como a luz
};
Veiled veiledAt(float4 light, float ahead) {
    // Uma faísca só soma luz e não cobre nada: conta pelo brilho.
    const float counts = saturate(max(light.a, max(light.r, max(light.g, light.b))));
    return { light, float4(ahead * counts, counts, 0, counts) };
}

#endif
