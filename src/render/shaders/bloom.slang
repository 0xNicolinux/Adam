// O brilho em volta do que é claro, e a claridade média da imagem. As duas saem da mesma pilha de
// imagens, cada uma com metade do lado da anterior (Jimenez, SIGGRAPH 2014).
#include "render/shaders/table.slang"

struct Push {
    uint source;
    uint below;  // ao subir: a soma das menores. Na média: a média do quadro anterior
    float part;  // ao descer, 1 na primeira. Na média: quanto dela muda neste quadro
};
[[vk::push_constant]] Push push;

struct Varying {
    float4 position : SV_Position;
    float2 uv;
};

[shader("vertex")]
Varying bloomVertex(uint vertex : SV_VulkanVertexID) {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return { float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1), uv };
}

float brightness(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }

float3 at(float2 uv, float2 step, float x, float y) {
    return textures[push.source].SampleLevel(smooth, uv + step * float2(x, y), 0).rgb;
}

// Um quadradinho de quatro. Na primeira descida, um ponto só muito claro não pode piscar a tela toda.
float4 group(float3 a, float3 b, float3 c, float3 d) {
    const float3 mean = (a + b + c + d) / 4;
    const float weight = push.part > 0 ? 1 / (1 + brightness(mean)) : 1;
    return float4(mean * weight, weight);
}

[shader("fragment")]
float4 downFragment(Varying in) : SV_Target {
    const float2 step = 1 / sizeOf(push.source);
    const float3 a = at(in.uv, step, -2, -2), b = at(in.uv, step, 0, -2), c = at(in.uv, step, 2, -2);
    const float3 d = at(in.uv, step, -2, 0), e = at(in.uv, step, 0, 0), f = at(in.uv, step, 2, 0);
    const float3 g = at(in.uv, step, -2, 2), h = at(in.uv, step, 0, 2), i = at(in.uv, step, 2, 2);
    const float4 inner = group(at(in.uv, step, -1, -1), at(in.uv, step, 1, -1), at(in.uv, step, -1, 1), at(in.uv, step, 1, 1));
    const float4 sum = inner * 0.5 + (group(a, b, d, e) + group(b, c, e, f) + group(d, e, g, h) + group(e, f, h, i)) * 0.125;
    return float4(max(sum.rgb / sum.w, 0), 0);
}

[shader("fragment")]
float4 upFragment(Varying in) : SV_Target {
    const float2 step = 1 / sizeOf(push.below);
    float3 wide = 0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const float weight = (2 - abs(x)) * (2 - abs(y)) / 16.0;
            wide += textures[push.below].SampleLevel(smooth, in.uv + step * float2(x, y), 0).rgb * weight;
        }
    }
    return float4(lerp(at(in.uv, step, 0, 0), wide, 0.65), 0);
}

// A média é do logaritmo, como o olho faz: uma lâmpada não vale mais que a sala inteira.
[shader("fragment")]
float4 meanFragment(Varying in) : SV_Target {
    float sum = 0;
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            const float2 uv = (float2(x, y) + 0.5) / 8;
            sum += log2(max(brightness(textures[push.source].SampleLevel(smooth, uv, 0).rgb), 1e-4));
        }
    }
    const float now = sum / 64;
    return float4(push.part >= 1 ? now : lerp(textures[push.below].Load(int3(0, 0, 0)).r, now, push.part), 0, 0, 0);
}
