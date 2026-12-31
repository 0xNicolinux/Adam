// Os transparentes calculados em metade do lado: a distância da cena nesse tamanho, e a volta deles à cena.
#include "render/shaders/scene.slang"

// Igual a Push em passes/veils.cpp.
struct Push {
    Frame* frame;
    uint depth;  // a da cena
    uint small;  // e em metade do lado
    uint light;  // o que eles pintaram
    uint ahead;  // e a que distância
};
[[vk::push_constant]] Push push;

struct Varying {
    float4 position : SV_Position;
    float2 uv;
};

[shader("vertex")]
Varying veilsVertex(uint vertex : SV_VulkanVertexID) {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return { float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1), uv };
}

// De cada quatro pontos, o mais perto ou o mais longe, em xadrez: um galho fino e o céu atrás dele têm, os dois, quem os represente.
[shader("fragment")]
float2 shrinkFragment(Varying in) : SV_Target {
    const int2 cell = int2(in.position.xy), last = int2(sizeOf(push.depth)) - 1;
    float near = 0, far = 1e9;
    for (int k = 0; k < 4; ++k) {
        const float one = textures[push.depth].Load(int3(min(cell * 2 + int2(k & 1, k >> 1), last), 0)).r;
        near = max(near, one);
        far = min(far, one);
    }
    return float2(((cell.x + cell.y) & 1) != 0 ? near : far, 0);
}

struct Mixed {
    float4 light : SV_Target0;
    float4 ahead : SV_Target1;
};

float aheadOf(float depth) { return depth > 0 ? push.frame.ahead(depth) : 1e5; }

// A média dos vizinhos, que apaga a trama do sorteio dos passos, só de quem tem atrás algo à mesma distância.
[shader("fragment")]
Mixed mixFragment(Varying in) {
    const float2 size = sizeOf(push.light), p = in.uv * size - 0.5;
    const int2 base = int2(floor(p)), last = int2(size) - 1;
    const float here = aheadOf(textures[push.depth].Load(int3(int2(in.position.xy), 0)).r);
    float4 sum = 0;
    float2 far = 0;
    float weights = 0;
    for (int y = -1; y <= 2; ++y) {
        for (int x = -1; x <= 2; ++x) {
            const float2 inside = saturate(1.5 - abs(float2(base + int2(x, y)) - p));
            if (inside.x * inside.y <= 0) continue;
            const int3 cell = int3(clamp(base + int2(x, y), 0, last), 0);
            const float there = aheadOf(textures[push.small].Load(cell).r);
            const float weight = inside.x * inside.y * (exp(-abs(there - here) / (min(there, here) * 0.05 + 0.3)) + 1e-4);
            sum += textures[push.light].Load(cell) * weight;
            far += textures[push.ahead].Load(cell).xy * weight;
            weights += weight;
        }
    }
    sum /= weights;
    far /= weights;
    if (all(sum <= 0)) discard;
    return { sum, float4(far, 0, saturate(far.y)) };
}
