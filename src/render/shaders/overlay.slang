// A interface por cima da cena. As cores já estão na curva da tela e multiplicadas pelo alfa.
#include "render/shaders/table.slang"

struct Corner {
    float2 at;
    uint color;
    float2 uv;
};

struct Stop {
    float4 color;
    float place;
    float3 unused;
};

struct Gradient {
    uint kind;  // 0: em linha; 1: em círculo; 2: em volta
    uint count;
    uint repeats;
    uint unused;
    float2 start, along;
    Stop stops[16];
};

static const uint isGradient = 0xffffffff;

struct Push {
    Corner* corners;
    uint* indices;
    Gradient* gradient;
    float4 turn[4];      // por linhas
    float2 shift;
    float2 size;  // da tela
    uint image;  // 0 é nenhuma; isGradient, o degradê
    uint mask;  // o recorte; 0 é nenhum
};
[[vk::push_constant]] Push push;

struct Varying {
    float4 position : SV_Position;
    float4 color;
    float2 uv;
};

float4 unpack(uint c) { return float4(c & 255, (c >> 8) & 255, (c >> 16) & 255, c >> 24) / 255; }

[shader("vertex")]
Varying overlayVertex(uint vertex : SV_VulkanVertexID) {
    const Corner corner = push.corners[push.indices[vertex]];
    const float4 at = float4(corner.at + push.shift, 0, 1);
    const float x = dot(push.turn[0], at), y = dot(push.turn[1], at), w = dot(push.turn[3], at);
    Varying out;
    out.position = float4(x * 2 / push.size.x - w, w - y * 2 / push.size.y, 0, w);
    out.color = unpack(corner.color);
    out.uv = corner.uv;
    return out;
}

float4 paint(Gradient* g, float2 at, float2 pixel) {
    float t;
    const float2 away = at - g.start;
    if (g.kind == 0) t = dot(g.along, away) / dot(g.along, g.along);
    else if (g.kind == 1) t = length(g.along * away);
    else {
        const float2 v = float2(g.along.x * away.x + g.along.y * away.y, g.along.x * away.y - g.along.y * away.x);
        t = 0.5 + atan2(-v.x, v.y) / (2 * 3.14159265);
    }
    const float first = g.stops[0].place, last = g.stops[g.count - 1].place;
    if (g.repeats != 0) t = first + (t - first) - floor((t - first) / (last - first)) * (last - first);
    float4 color = g.stops[0].color;
    for (uint i = 1; i < g.count; ++i) {
        const float a = g.stops[i - 1].place, b = g.stops[i].place;
        color = lerp(color, g.stops[i].color, b > a ? saturate((t - a) / (b - a)) : (t >= b ? 1.0 : 0.0));
    }
    // Um grão menor que um tom esconde as faixas.
    const float grain = frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715)))) - 0.5;
    return color * (1 + grain / 255 * 2);
}

float cut(float2 pixel) { return push.mask != 0 ? textures[push.mask].Load(int3(int2(pixel), 0)).r : 1; }

[shader("fragment")]
float4 overlayFragment(Varying in) : SV_Target {
    float4 color = in.color;
    if (push.image == isGradient) color *= paint(push.gradient, in.uv, in.position.xy);
    else if (push.image != 0) color *= textures[push.image].Sample(smooth, in.uv);
    return color * cut(in.position.xy);
}

// O recorte: 1 onde se pode pintar. Com mask, o que já havia; sem, image diz se a malha abre ou fecha.
[shader("fragment")]
float2 maskFragment(Varying in) : SV_Target {
    return push.mask != 0 ? cut(in.position.xy) : push.image != 0 ? 1.0 : 0.0;
}
