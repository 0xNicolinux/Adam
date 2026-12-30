// Da luz de verdade, que não tem teto, para as cores da tela.
#include "render/shaders/table.slang"

struct Push {
    uint source;
    uint mode;  // 0: imagem final; 1: profundidade em cinza; 2: a luz, sem o ajuste; 3: só amplia, em quadrados
    float exposure;
    uint bloom;      // a luz espalhada; só vale se bloomed > 0
    float bloomed;
    uint mean;       // a claridade média; só vale se adapted > 0
    float adapted;
    float contrast;
    float saturation;
    float warmth;
    float vignette;
    float crisping;  // de 0 a 1: devolve a nitidez que a soma dos quadros tira
    float3 shadows;  // multiplica as partes escuras
    float grain;     // grão de filme
    float3 lights;   // e as claras
    float time;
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
    // O AgX puro é lavado de propósito, à espera do ajuste de cada cena.
    c = pow(max(c, 0), push.contrast);
    const float tone = dot(c, float3(0.2126, 0.7152, 0.0722));
    c = max(lerp(tone, c, push.saturation), 0) * lerp(push.shadows, push.lights, smoothstep(0, 0.85, tone));
    return float3(dot(c, float3(1.19687900512017, -0.0980208811401368, -0.0990297440797205)),
                  dot(c, float3(-0.0528968517574562, 1.15190312990417, -0.0989611768448433)),
                  dot(c, float3(-0.0529716355144438, -0.0980434501171241, 1.15107367264116)));
}

// Meio tom de ruído fixo por pixel (Jimenez, interleaved gradient noise): esconde faixas em céu e parede.
float grain(float2 pixel) {
    return (frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715)))) - 0.5) / 255;
}

float3 calm(float3 c) { return c / (1 + max(c.r, max(c.g, c.b))); }

// Afasta o ponto da média dos vizinhos, sem passar do mais claro nem do mais escuro deles: não cria halo.
float3 crisped(int2 at, float amount) {
    const int2 last = int2(sizeOf(push.source)) - 1;
    const float3 here = calm(textures[push.source].Load(int3(at, 0)).rgb);
    float3 sum = 0, low = here, high = here;
    static const int2 sides[4] = { int2(1, 0), int2(-1, 0), int2(0, 1), int2(0, -1) };
    for (int i = 0; i < 4; ++i) {
        const float3 c = calm(textures[push.source].Load(int3(clamp(at + sides[i], 0, last), 0)).rgb);
        sum += c;
        low = min(low, c);
        high = max(high, c);
    }
    const float3 out = clamp(here + (here - sum / 4) * amount, low, high);
    return out / max(1 - max(out.r, max(out.g, out.b)), 1e-3);
}

[shader("fragment")]
float4 toneFragment(Varying in) : SV_Target {
    if (push.mode == 3) return textures[push.source].Load(int3(int2(in.position.xy) / int(push.exposure), 0));
    float3 light = textures[push.source].SampleLevel(crisp, in.uv, 0).rgb;
    if (push.crisping > 0) light = crisped(int2(in.position.xy), push.crisping);
    if (push.mode == 1) return float4(light.rrr, 1);
    if (push.mode == 2) return float4(pow(saturate(light), 1 / 2.2), 1);
    if (push.bloomed > 0) light = lerp(light, textures[push.bloom].SampleLevel(smooth, in.uv, 0).rgb, push.bloomed);
    if (push.adapted > 0) {
        // Leva a média ao cinza médio, sem clarear a noite até virar dia.
        const float mean = exp2(textures[push.mean].Load(int3(0, 0, 0)).r);
        light *= pow(clamp(0.18 / mean, 0.2, 6), push.adapted);
    }
    light *= float3(1 + 0.22 * push.warmth, 1, 1 - 0.22 * push.warmth);
    const float2 out2 = in.uv * 2 - 1;
    light *= lerp(1, exp(-dot(out2, out2) * 0.8), push.vignette);
    float3 color = agx(light * push.exposure);
    if (push.grain > 0) {
        // Mais forte nos tons médios, como no filme.
        const float2 cell = in.position.xy + frac(push.time * 7.13) * float2(311, 173);
        const float dust = frac(sin(dot(cell, float2(12.9898, 78.233))) * 43758.5453) - 0.5;
        color += dust * push.grain * 0.12 * (1 - abs(dot(color, float3(0.2126, 0.7152, 0.0722)) - 0.4));
    }
    return float4(saturate(color + grain(in.position.xy)), 1);
}
