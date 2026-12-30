// O antisserrilhado: soma os quadros anteriores, cada um com um desvio menor que um ponto. A imagem que sai
// pode ser maior que a que entra.
#include "render/shaders/scene.slang"

struct Push {
    Frame* frame;
    uint light;
    uint depth;
    uint motion;
    uint veiled;    // quanto os transparentes cobrem cada ponto; 0 = não há
    uint pastAhead; // a que distância estava o que ele mostrava, quanto um transparente o cobria e o brilho em volta
    uint past;      // o resultado do quadro anterior; o alfa conta quantos quadros ele já soma
    float2 jitter;  // o desvio deste quadro, em pontos da imagem que entra
    uint fresh;     // 1 = não há quadro anterior
};
[[vk::push_constant]] Push push;

struct Varying {
    float4 position : SV_Position;
    float2 uv;
};

[shader("vertex")]
Varying temporalVertex(uint vertex : SV_VulkanVertexID) {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return { float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1), uv };
}

// Um ponto muito claro não pode pesar mais que os vizinhos, ou a borda dele continua em degraus.
// Nem infinito: dividido por ele mesmo, ele não dá número nenhum e fica preto.
float3 calm(float3 c) { c = min(c, 6e4); return c / (1 + max(c.r, max(c.g, c.b))); }
float3 bright(float3 c) { return c / max(1 - max(c.r, max(c.g, c.b)), 1e-3); }

// Brilho e duas diferenças de cor: as cores vizinhas ocupam uma caixa menor do que em vermelho, verde e azul.
float3 split(float3 c) {
    return float3(dot(c, float3(0.25, 0.5, 0.25)), dot(c, float3(0.5, 0, -0.5)), dot(c, float3(-0.25, 0.5, -0.25)));
}
float3 join(float3 c) {
    return float3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z);
}

// Catmull-Rom em 9 leituras lisas: reler o passado muitas vezes não o borra.
float4 readPast(float2 uv) {
    const float2 size = sizeOf(push.past);
    const float2 at = uv * size;
    const float2 base = floor(at - 0.5) + 0.5;
    const float2 f = at - base;
    const float2 w0 = f * (-0.5 + f * (1 - 0.5 * f));
    const float2 w1 = 1 + f * f * (-2.5 + 1.5 * f);
    const float2 w2 = f * (0.5 + f * (2 - 1.5 * f));
    const float2 w3 = f * f * (-0.5 + 0.5 * f);
    const float2 w12 = w1 + w2;
    const float2 xs[3] = { (base - 1) / size, (base + w2 / w12) / size, (base + 2) / size };
    const float2 ws[3] = { w0, w12, w3 };
    float4 sum = 0;
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 3; ++x) {
            sum += textures[push.past].SampleLevel(smooth, float2(xs[x].x, xs[y].y), 0) * (ws[x].x * ws[y].y);
        }
    }
    return max(sum, 0);
}

// Traz a cor de fora da caixa para a borda dela, na direção do centro.
float3 clipped(float3 c, float3 center, float3 reach) {
    const float3 away = c - center;
    const float3 part = abs(away) / max(reach, 1e-6);
    return center + away / max(1, max(part.x, max(part.y, part.z)));
}

// Uma borda sem passado, alisada só com este quadro: a média ao longo dela, como no FXAA.
float3 alongEdge(float2 at, float2 size, float rows[9], float3 now) {
    const float2 across = float2(rows[2] + 2 * rows[5] + rows[8] - rows[0] - 2 * rows[3] - rows[6],
                                 rows[6] + 2 * rows[7] + rows[8] - rows[0] - 2 * rows[1] - rows[2]);
    float low = rows[0], high = rows[0];
    for (int i = 1; i < 9; ++i) {
        low = min(low, rows[i]);
        high = max(high, rows[i]);
    }
    if (high - low < 0.04) return now;
    const float2 slant = float2(-across.y, across.x);
    const float2 along = clamp(slant / max(min(abs(slant.x), abs(slant.y)), 0.02), -8, 8);
    float3 near = 0, far = 0;
    for (int i = -1; i <= 1; i += 2) {
        near += split(calm(max(textures[push.light].SampleLevel(smooth, (at + along * (i / 6.0)) / size, 0).rgb, 0))) / 2;
        far += split(calm(max(textures[push.light].SampleLevel(smooth, (at + along * (i / 2.0)) / size, 0).rgb, 0))) / 4;
    }
    far += near / 2;
    // Longe demais ela já é outra borda.
    return far.x < low || far.x > high ? near : far;
}

// O que ficava ali no quadro anterior estava na frente deste ponto e saiu: a cor guardada é de outra coisa.
bool uncovered(float2 uv, float2 before, float depth) {
    Frame* then = push.frame.past;
    const float4 p = then.clip.apply(push.frame.place(float2(uv.x * 2 - 1, 1 - uv.y * 2), depth));
    const float2 cell = clamp(before * sizeOf(push.pastAhead), 0, sizeOf(push.pastAhead) - 1);
    const float was = textures[push.pastAhead].Load(int3(int2(cell), 0)).r;
    const float expected = depth > 0 ? then.ahead(p.z / p.w) : 1e4;
    return was < expected - 0.1 - 0.05 * abs(expected);
}

struct Summed {
    float4 light : SV_Target0;
    float4 ahead : SV_Target1;
};

[shader("fragment")]
Summed temporalFragment(Varying in) {
    const float2 size = sizeOf(push.light);
    const float2 at = in.uv * size;
    const int2 middle = int2(floor(at));
    float3 sum = 0, first = 0, second = 0;
    float2 broad = 0;  // o brilho em volta, que o desvio de cada quadro quase não muda
    float weights = 0, change = 0, nearest = -1, farthest = 1;  // change: quanto a cor muda sozinha, como na água
    int2 front = middle;
    float rows[9];
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const int2 cell = clamp(middle + int2(x, y), 0, int2(size) - 1);
            const float4 texel = textures[push.light].Load(int3(cell, 0));
            const float3 color = split(calm(max(texel.rgb, 0)));
            // O lugar que este ponto de fato viu, sem o desvio.
            const float2 away = float2(cell) + 0.5 - push.jitter - at;
            const float weight = exp(-3 * dot(away, away));
            rows[(y + 1) * 3 + x + 1] = color.x;
            sum += color * weight;
            weights += weight;
            broad += float2(color.x, 1) * exp(-dot(away, away));
            first += color;
            second += color * color;
            // Na borda vale o movimento de quem está na frente.
            const float depth = textures[push.depth].Load(int3(cell, 0)).r;
            farthest = min(farthest, depth);
            if (depth > nearest) {
                nearest = depth;
                front = cell;
                change = texel.a * 0.8;
            }
        }
    }
    float3 now = sum / weights;
    const float veil = push.veiled != 0 ? textures[push.veiled].SampleLevel(smooth, in.uv, 0).y : 0;
    const float glow = broad.x / broad.y;
    const float4 ahead = float4(nearest > 0 ? min(push.frame.ahead(nearest), 1e4) : 1e4, veil, glow, 0);
    const float2 before = in.uv - textures[push.motion].Load(int3(front, 0)).xy;
    if (push.fresh != 0) return { float4(bright(join(now)), 1), ahead };
    // Um ponto a mais em volta: o desvio de cada quadro muda quem ocupa a borda de algo parado.
    float around = nearest;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            if (max(abs(x), abs(y)) < 2) continue;
            around = max(around, textures[push.depth].Load(int3(clamp(middle + int2(x, y), 0, int2(size) - 1), 0)).r);
        }
    }
    const bool lost = any(before < 0) || any(before > 1) || uncovered(in.uv, before, around);
    const float4 past = lost ? float4(0) : readPast(before);
    const float smoothing = saturate(1 - past.a / 4);
    if (smoothing > 0) now = lerp(now, alongEdge(at + push.jitter, size, rows, now), smoothing);
    if (lost) return { float4(bright(join(now)), 1), ahead };
    const float3 mean = first / 9;
    const float3 spread = sqrt(max(second / 9 - mean * mean, 0));
    // Parado, aceita mais do passado: detalhes finos não piscam. Em movimento, menos, para não deixar rastro.
    const float speed = length((in.uv - before) * sizeOf(push.past));
    const float3 old = split(calm(past.rgb));
    const float3 kept = clipped(old, mean, spread * lerp(1.7, 1.1, saturate(speed)));
    const float count = min(past.a, 15);
    float part = 1 / (count + 1);
    part = max(part, saturate(change) * 0.35);
    // Uma partícula passou por aqui: o movimento guardado é o do fundo, e o passado mostra outra coisa.
    const float2 then = textures[push.pastAhead].SampleLevel(smooth, before, 0).yz;
    part = max(part, smoothstep(0.03, 0.3, abs(veil - then.x)));
    // O brilho em volta mudou, e não por algo ter se movido: foi a luz, como na sombra de quem anda.
    const float contrast = max(spread.x * 3, 0.03);
    // Na beira de um objeto não dá para saber: ali o desvio também muda o brilho. A água já diz que muda sozinha.
    const float sheer = push.frame.ahead(max(farthest, 1e-6)) / push.frame.ahead(max(nearest, 1e-6)) - 1;
    const float relit = change > 0 ? 0 : 0.6 * smoothstep(0.07, 0.25, abs(glow - then.y) / contrast) * smoothstep(0.03, 0.01, sheer);
    part = max(part, relit);
    // Com a luz mudada a conta recomeça: senão, o pouco que sobrou do passado demoraria a sair.
    return { float4(bright(join(lerp(kept, now, part))), min(count + 1, 1 / max(relit, 1e-3))), ahead };
}
