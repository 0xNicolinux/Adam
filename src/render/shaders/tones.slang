// Da luz de verdade, que não tem teto, para as cores da tela.
#include "render/shaders/table.slang"

struct Push {
    uint source;
    uint mode;  // 0: imagem final; 1: profundidade em cinza; 2: a luz, sem o ajuste
    float exposure;
};
[[vk::push_constant]] Push push;

struct Varying {
    float4 position : SV_Position;
    float2 uv;
};

// Um triângulo maior que a tela a cobre inteira.
[shader("vertex")]
Varying toneVertex(uint vertex : SV_VulkanVertexID) {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return { float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1), uv };
}

// AgX, no ajuste polinomial de Benjamin Wrensch (MIT). O resultado já está na curva da tela.
float3 agx(float3 c) {
    c = float3(dot(c, float3(0.842479062253094, 0.0784335999999992, 0.0792237451477643)),
               dot(c, float3(0.0423282422610123, 0.878468636469772, 0.0791661274605434)),
               dot(c, float3(0.0423756549057051, 0.0784336, 0.879142973793104)));
    c = saturate((log2(max(c, 1e-10)) + 12.47393) / (4.026069 + 12.47393));
    const float3 c2 = c * c;
    const float3 c4 = c2 * c2;
    c = 15.5 * c4 * c2 - 40.14 * c4 * c + 31.96 * c4 - 6.868 * c2 * c + 0.4298 * c2 + 0.1191 * c - 0.00232;
    // O AgX puro é lavado de propósito, à espera de um ajuste. Cada cena terá o seu; este é o de partida.
    c = pow(max(c, 0), 1.25);
    c = max(lerp(dot(c, float3(0.2126, 0.7152, 0.0722)), c, 1.3), 0);
    return float3(dot(c, float3(1.19687900512017, -0.0980208811401368, -0.0990297440797205)),
                  dot(c, float3(-0.0528968517574562, 1.15190312990417, -0.0989611768448433)),
                  dot(c, float3(-0.0529716355144438, -0.0980434501171241, 1.15107367264116)));
}

// Meio tom de ruído fixo por pixel (Jimenez, interleaved gradient noise): esconde faixas em céu e parede.
float grain(float2 pixel) {
    return (frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715)))) - 0.5) / 255;
}

[shader("fragment")]
float4 toneFragment(Varying in) : SV_Target {
    const float3 light = textures[push.source].SampleLevel(crisp, in.uv, 0).rgb;
    if (push.mode == 1) return float4(light.rrr, 1);
    if (push.mode == 2) return float4(pow(saturate(light), 1 / 2.2), 1);
    return float4(saturate(agx(light * push.exposure) + grain(in.position.xy)), 1);
}
