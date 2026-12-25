// O antisserrilhado: soma os quadros anteriores, cada um com um desvio menor que um ponto. A imagem que sai
// pode ser maior que a que entra.
#include "render/shaders/table.slang"

struct Push {
    uint light;
    uint depth;
    uint motion;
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
float3 calm(float3 c) { return c / (1 + max(c.r, max(c.g, c.b))); }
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

[shader("fragment")]
float4 temporalFragment(Varying in) : SV_Target {
    const float2 size = sizeOf(push.light);
    const float2 at = in.uv * size;
    const int2 middle = int2(floor(at));
    float3 sum = 0, first = 0, second = 0;
    float weights = 0, change = 0, nearest = -1;
    int2 front = middle;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const int2 cell = clamp(middle + int2(x, y), 0, int2(size) - 1);
            const float4 texel = textures[push.light].Load(int3(cell, 0));
            const float3 color = split(calm(max(texel.rgb, 0)));
            // O lugar que este ponto de fato viu, sem o desvio.
            const float2 away = float2(cell) + 0.5 - push.jitter - at;
            const float weight = exp(-3 * dot(away, away));
            sum += color * weight;
            weights += weight;
            first += color;
            second += color * color;
            change = max(change, texel.a * weight);
            // Na borda vale o movimento de quem está na frente.
            const float depth = textures[push.depth].Load(int3(cell, 0)).r;
            if (depth > nearest) {
                nearest = depth;
                front = cell;
            }
        }
    }
    const float3 now = sum / weights;
    const float2 before = in.uv - textures[push.motion].Load(int3(front, 0)).xy;
    if (push.fresh != 0 || any(before < 0) || any(before > 1)) return float4(bright(join(now)), 1);

    const float4 past = readPast(before);
    const float3 mean = first / 9;
    const float3 spread = sqrt(max(second / 9 - mean * mean, 0));
    // Parado, aceita mais do passado: detalhes finos não piscam. Em movimento, menos, para não deixar rastro.
    const float speed = length((in.uv - before) * sizeOf(push.past));
    const float3 old = split(calm(past.rgb));
    const float3 kept = clipped(old, mean, spread * lerp(1.7, 1.1, saturate(speed)));
    const float count = min(past.a, 15);
    float part = 1 / (count + 1);
    part = max(part, saturate(change) * 0.35);
    return float4(bright(join(lerp(kept, now, part))), count + 1);
}
