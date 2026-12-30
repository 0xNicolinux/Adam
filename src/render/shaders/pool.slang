// A água parada ou de rio: uma caixa cheia, com ondas na face de cima.
#ifndef POOL
#define POOL
#include "render/shaders/noise.slang"
#include "render/shaders/scene.slang"

static const uint waveCount = 7;

// Entorta o plano devagar: em água aberta, nenhuma crista atravessa a vista em linha reta. Igual em estado/pool.cpp.
float2 swayed(float2 p, float longest) {
    const float2 q = p / longest;
    return p + longest * float2(0.15 * sin(q.y * 1.5 + 1.3) + 0.19 * sin(q.x * 0.82 - q.y * 0.58), 0.17 * sin(q.x * 1.3 + 0.4) + 0.15 * sin(q.y * 0.91 + q.x * 0.53));
}

// Altura e inclinação da água. As ondas menores que um ponto da tela, de tamanho pixel, ficam de fora: lost soma a
// inclinação delas ao quadrado, que vira aspereza, e crest diz quanto o lugar é uma crista.
float3 waveAt(Pool* pool, float2 p, float pixel, out float lost, out float crest) {
    lost = crest = 0;
    float3 sum = 0;
    const float2 q = swayed(p - pool.flow * pool.time, pool.waveSize);
    for (uint i = 0; i < waveCount && pool.waves > 0; ++i) {
        const float4 kind = pool.kinds[i];
        const float k = length(kind.xy), size = 6.2831853 / k;
        const float shown = saturate(size / max(pixel * 3, 1e-6) - 1);
        const float slope = kind.w * k;
        lost += slope * slope * 0.5 * (1 - shown * shown);
        if (shown <= 0) continue;
        float high, steep;
        sincos(dot(kind.xy, q) + kind.z, high, steep);
        sum += float3(high, kind.xy * steep) * (kind.w * shown);
        crest += high * slope * shown;
    }
    for (uint r = 0; r < pool.ringCount; ++r) {
        const Ring ring = pool.rings[r];
        const float2 path = p - ring.at;
        const float far = max(length(path), 1e-3);
        // Um anel de poucas cristas corre para fora e se desfaz.
        // Um anel alto também é largo: a água não faz paredes.
        const float broad = max(ring.height / 0.03, 1);
        const float crest = far - ring.age * 1.1, wide = 0.18 * broad + ring.age * 0.12, k = 6.2831853 / (0.28 * broad + ring.age * 0.05);
        const float near = exp(-crest * crest / (wide * wide)) * exp(-ring.age * 1.1) * ring.height * saturate(ring.age * 6);
        const float slope = near * (cos(crest * k) * k - sin(crest * k) * 2 * crest / (wide * wide));
        sum += float3(near * sin(crest * k), path / far * slope);
    }
    return sum;
}
float3 waveAt(Pool* pool, float2 p, float pixel) {
    float lost, crest;
    return waveAt(pool, p, pixel, lost, crest);
}

// As mesmas ondas, só a altura, para quem procura a água em muitos pontos: o que não muda de um para o outro
// fica pronto.
struct Heights {
    float4 waves[waveCount];  // rumo vezes 2π sobre o comprimento, fase e altura
    uint count;
    float height(Pool* pool, float2 p, float pixel) {
        if (pool.ringCount > 0) return waveAt(pool, p, pixel).x;
        if (count == 0) return 0;
        const float2 q = swayed(p - pool.flow * pool.time, pool.waveSize);
        float sum = 0;
        for (uint i = 0; i < count; ++i) sum += sin(dot(waves[i].xy, q) + waves[i].z) * waves[i].w;
        return sum;
    }
};
Heights heightsOf(Pool* pool, float pixel) {
    Heights out;
    out.count = 0;
    for (uint i = 0; i < waveCount; ++i) {
        const float4 kind = pool.kinds[i];
        const float shown = saturate(6.2831853 / (length(kind.xy) * max(pixel * 3, 1e-6)) - 1);
        out.waves[i] = float4(kind.xyz, kind.w * shown);
        // Vão da maior para a menor: some uma, somem as seguintes.
        if (shown > 0 && pool.waves > 0) out.count = i + 1;
    }
    return out;
}

// As ondulações do vento em água aberta, pequenas demais para ter altura: três tamanhos de um desenho pronto
// (render/noise.cpp) que andam para lados diferentes, mais fortes onde passa uma rajada. Só a inclinação; o que o ponto não
// mostra soma em lost. side e along: quanto da água cabe em um ponto da tela, nos dois sentidos dela.
float2 ripples(Pool* pool, uint table, float2 p, float2 side, float2 along, inout float lost) {
    const float open = smoothstep(4, 12, pool.waveSize) * saturate(pool.waves * 20);
    if (open <= 0) return 0;
    // O rumo, de cosseno e seno, o lado do desenho, a velocidade e quanto vale.
    static const float2 turns[3] = { { 0.92, 0.39 }, { -0.54, 0.84 }, { 0.21, -0.98 } };
    static const float3 kinds[3] = { { 5.3, 0.052, 1.1 }, { 1.37, -0.11, 1.0 }, { 0.31, 0.26, 0.75 } };
    const float broad = pool.waveSize * 34;
    const float gust = saturate(textures[table].SampleGrad(tiled, p / broad + pool.time * float2(0.0021, 0.0013), side / broad, along / broad).b * 1.9 - 0.45);
    // Um lago quase parado espelha a margem; o mar grosso não espelha nada.
    const float chop = (0.03 + min(pool.waves, 2) * 0.155) * (0.45 + 1.1 * gust) * open;
    float2 sum = 0;
    for (uint i = 0; i < 3; ++i) {
        const float2 turn = turns[i];
        const float size = kinds[i].x * pool.waveSize;
        const float2x2 to = float2x2(turn.x, turn.y, -turn.y, turn.x) * (1 / size);
        const float4 found = textures[table].SampleGrad(tiled, mul(to, p) + float2(kinds[i].y, kinds[i].y * 0.31) * pool.time * 0.35, mul(to, side), mul(to, along));
        const float2 slope = (found.xy - 0.5) * 2;
        const float much = chop * kinds[i].z;
        lost += max(found.a - dot(slope, slope), 0) * much * much;
        sum += float2(turn.x * slope.x - turn.y * slope.y, turn.y * slope.x + turn.x * slope.y) * much;
    }
    return sum;
}

// Quanto de cada cor sobra depois de alguns metros dentro dela.
float3 lets(Pool* pool, float meters) {
    const float3 color = pool.color;
    return exp(-(1.05 - color / max(max(color.r, color.g), max(color.b, 1e-3))) * meters / pool.clear);
}

#endif
