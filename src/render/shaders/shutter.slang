// O desfoque de movimento: o que correu pela tela durante o quadro deixa um rastro do tamanho do que andou.
// Cada bloco sabe o maior movimento dele, e a mistura respeita quem está na frente (McGuire, 2012).
#include "render/shaders/scene.slang"

struct Push {
    Frame* frame;
    uint light;
    uint motion;   // na primeira redução, o de cada ponto; na segunda, o da primeira; na mistura, o de cada ponto
    uint depth;
    uint blocks;   // o maior movimento de cada bloco
    float open;    // que parte do quadro o obturador fica aberto
    float most;    // o maior rastro, em pontos
};
[[vk::push_constant]] Push push;

struct Varying {
    float4 position : SV_Position;
    float2 uv;
};

[shader("vertex")]
Varying shutterVertex(uint vertex : SV_VulkanVertexID) {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return { float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1), uv };
}

// O maior de cada quadrado de seis por seis.
[shader("fragment")]
float2 largestFragment(Varying in) : SV_Target {
    const int2 first = int2(in.position.xy) * 6, last = int2(sizeOf(push.motion)) - 1;
    float2 best = 0;
    for (int i = 0; i < 36; ++i) {
        const float2 here = textures[push.motion].Load(int3(min(first + int2(i % 6, i / 6), last), 0)).xy;
        if (dot(here, here) > dot(best, best)) best = here;
    }
    return best;
}

float3 calm(float3 c) { return c / (1 + max(c.r, max(c.g, c.b))); }

[shader("fragment")]
float4 shutterFragment(Varying in) : SV_Target {
    Frame* frame = push.frame;
    const float2 size = sizeOf(push.light), block = 1 / sizeOf(push.blocks);
    const float4 whole = textures[push.light].Load(int3(int2(in.position.xy), 0));
    float2 way = 0;
    float longest = 0;
    for (int i = 0; i < 9; ++i) {
        const float2 near = textures[push.blocks].SampleLevel(crisp, in.uv + float2(i % 3 - 1, i / 3 - 1) * block, 0).xy;
        const float far = length(near * size);
        if (far > longest) {
            longest = far;
            way = near;
        }
    }
    way *= push.open;
    longest *= push.open;
    if (longest > push.most) {
        way *= push.most / longest;
        longest = push.most;
    }
    if (longest < 0.7) return whole;
    // A borda lisa pertence a quem está na frente: sem isso sobra um fio de um ponto em volta.
    const float2 texel = 1 / sizeOf(push.depth);
    float nearest = -1;
    float2 front = in.uv;
    for (int i = 0; i < 9; ++i) {
        const float2 uv = in.uv + float2(i % 3 - 1, i / 3 - 1) * texel;
        const float depth = textures[push.depth].SampleLevel(crisp, uv, 0).r;
        if (depth > nearest) {
            nearest = depth;
            front = uv;
        }
    }
    const float ahead = min(frame.ahead(nearest), 1e4);
    const float own = min(length(textures[push.motion].SampleLevel(crisp, front, 0).xy * size) * push.open, push.most);
    const float noise = frac(scattered(uint2(in.position.xy)) + 0.61803399 * frame.turn) - 0.5;
    const float3 here = calm(whole.rgb);
    float3 sum = here;
    float weights = 1;
    const int count = int(clamp(longest * 0.8, 8, 28));
    for (int i = 0; i < count; ++i) {
        const float t = (float(i) + 0.5 + noise) / float(count) - 0.5;
        const float2 uv = in.uv + way * t;
        if (any(uv < 0) || any(uv > 1)) continue;
        const float there = min(frame.ahead(textures[push.depth].SampleLevel(crisp, uv, 0).r), 1e4);
        const float speed = min(length(textures[push.motion].SampleLevel(crisp, uv, 0).xy * size) * push.open, push.most);
        const float far = abs(t) * longest;
        const float over = saturate((ahead - there) / (0.03 * ahead)), under = saturate(1 - (ahead - there) / (0.05 * ahead));
        const float share = over * smoothstep(far * 0.9, far * 1.1 + 1, speed + 0.5) + under * smoothstep(far * 0.9, far * 1.1 + 1, own + 0.5);
        // O que não cobre este ponto vale a cor dele mesmo: a borda se desfaz em vez de clarear.
        sum += lerp(here, calm(textures[push.light].SampleLevel(smooth, uv, 0).rgb), saturate(share));
        weights += 1;
    }
    sum /= weights;
    return float4(sum / max(1 - max(sum.r, max(sum.g, sum.b)), 1e-3), whole.a);
}
