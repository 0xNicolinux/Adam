// Quanto da luz do ambiente chega a cada ponto, pelo método GTAO, e a sombra curta de quem encosta em algo.
#include "render/shaders/scene.slang"

struct Push {
    Frame* frame;
    uint depth;
    uint normals;
    uint raw;        // só na suavização: o resultado da primeira conta
    float reach;     // até que distância algo tapa a luz do ambiente, em metros
    float contact;   // e até onde a sombra curta procura
    float strength;
};
[[vk::push_constant]] Push push;

struct Varying {
    float4 position : SV_Position;
    float2 uv;
};

[shader("vertex")]
Varying occlusionVertex(uint vertex : SV_VulkanVertexID) {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return { float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1), uv };
}

float2 toScreen(float2 uv) { return float2(uv.x * 2 - 1, 1 - uv.y * 2); }

float depthAt(float2 uv) { return textures[push.depth].SampleLevel(crisp, uv, 0).r; }

float ahead(float depth) { return push.frame.ahead(depth); }

static const float pi = 3.14159265;

// O ângulo mais alto em que algo tapa o céu, de um dos lados.
float horizon(float2 uv, float2 along, float offset, float radius, float2 size, float3 at, float3 toEye, float lowest) {
    static const int steps = 4;
    float highest = lowest;
    for (int i = 0; i < steps; ++i) {
        const float t = (float(i) + offset) / float(steps);
        const float2 there = uv + along * ((t * t * radius + 1) / size);
        if (any(there < 0) || any(there > 1)) break;
        const float depth = depthAt(there);
        if (depth <= 0) continue;
        const float3 path = push.frame.place(toScreen(there), depth) - at;
        const float far = length(path);
        const float near = saturate(1.25 - 1.25 * far * far / (push.reach * push.reach));
        highest = max(highest, lerp(lowest, dot(path, toEye) / max(far, 1e-5), near));
    }
    return highest;
}

float openness(float2 uv, float2 size, float3 at, float3 normal, float3 toEye, float away, float2 noise) {
    Frame* frame = push.frame;
    const float metre = size.y / (2 * length(frame.up.xyz) * (frame.eye.w > 0 ? away : 1));
    const float radius = min(push.reach * metre, size.y * 0.18);
    if (radius < 2) return 1;
    const float3 right = normalize(frame.right.xyz), up = normalize(frame.up.xyz);
    static const int slices = 3;
    float open = 0;
    for (int s = 0; s < slices; ++s) {
        const float angle = (float(s) + noise.x) * pi / float(slices);
        const float2 turn = float2(cos(angle), sin(angle));
        const float3 dir = right * turn.x + up * turn.y;
        const float3 flat = dir - toEye * dot(dir, toEye);
        const float3 axis = normalize(cross(flat, toEye));
        const float3 inSlice = normal - axis * dot(normal, axis);
        const float size2 = max(length(inSlice), 1e-4);
        const float bend = sign(dot(flat, inSlice)) * acos(clamp(dot(inSlice, toEye) / size2, -1, 1));
        const float2 along = float2(turn.x, -turn.y);
        // Sem nada na frente, o céu começa onde a própria superfície o corta.
        const float ahead1 = horizon(uv, along, noise.y, radius, size, at, toEye, cos(bend + pi / 2));
        const float behind = horizon(uv, -along, noise.y, radius, size, at, toEye, cos(bend - pi / 2));
        const float h1 = acos(clamp(ahead1, -1, 1)), h0 = -acos(clamp(behind, -1, 1));
        const float s0 = bend + max(h0 - bend, -pi / 2), s1 = bend + min(h1 - bend, pi / 2);
        const float arc = (cos(bend) + 2 * s0 * sin(bend) - cos(2 * s0 - bend)) + (cos(bend) + 2 * s1 * sin(bend) - cos(2 * s1 - bend));
        open += size2 * arc * 0.25;
    }
    return saturate(open / float(slices));
}

// Segue até o sol por alguns centímetros: pega a sombra fina, no pé das coisas, que o atlas não mostra.
float touching(float3 at, float3 normal, float away, float noise) {
    Frame* frame = push.frame;
    if (push.contact <= 0 || dot(normal, frame.sunFrom.xyz) <= 0) return 1;
    static const int steps = 10;
    const float bias = 0.004 + away * 0.0008;
    const float3 start = at + normal * bias;
    for (int i = 0; i < steps; ++i) {
        const float t = (float(i) + noise) / float(steps);
        const float3 p = start + frame.sunFrom.xyz * (push.contact * t);
        const float4 clip = frame.onScreen(p);
        const float2 seen = clip.xy / clip.w;
        if (any(abs(seen) > 1)) break;
        const float depth = depthAt(float2(seen.x * 0.5 + 0.5, 0.5 - seen.y * 0.5));
        const float behind = ahead(clip.z / clip.w) - ahead(depth);
        // O que está muito à frente passa por cima; não é ele que encosta aqui.
        if (depth > 0 && behind > bias && behind < push.contact * 0.8 + bias) return smoothstep(0.6, 1, t);
    }
    return 1;
}

[shader("fragment")]
float2 occlusionFragment(Varying in) : SV_Target {
    const float depth = depthAt(in.uv);
    if (depth <= 0) return 1;
    Frame* frame = push.frame;
    const float3 at = frame.place(toScreen(in.uv), depth);
    const float3 normal = unfolded(textures[push.normals].SampleLevel(crisp, in.uv, 0).xy);
    const float3 toEye = frame.eye.w > 0 ? normalize(frame.eye.xyz - at) : -normalize(frame.forward.xyz);
    const uint2 cell = uint2(in.position.xy);
    const float2 noise = frac(float2(pattern(cell), pattern(cell.yx + uint2(1, 2))) + frame.turn * float2(0.7549, 0.5698));
    const float away = ahead(depth);
    const float open = push.strength > 0 ? openness(in.uv, sizeOf(push.depth), at, normal, toEye, away, noise) : 1;
    return float2(lerp(1, open, push.strength), touching(at, normal, away, noise.y));
}

// Junta os 16 vizinhos que estão na mesma superfície.
[shader("fragment")]
float2 calmFragment(Varying in) : SV_Target {
    const float depth = depthAt(in.uv);
    if (depth <= 0) return 1;
    Frame* frame = push.frame;
    const float2 one = 1 / sizeOf(push.depth);
    const float3 at = frame.place(toScreen(in.uv), depth);
    const float3 normal = unfolded(textures[push.normals].SampleLevel(crisp, in.uv, 0).xy);
    const float slack = 0.01 + ahead(depth) * 0.002;
    float2 sum = 0;
    float weights = 0;
    for (int y = -2; y < 2; ++y) {
        for (int x = -2; x < 2; ++x) {
            const float2 there = clamp(in.uv + float2(x, y) * one, one * 0.5, 1 - one * 0.5);
            const float other = depthAt(there);
            if (other <= 0) continue;
            const float off = abs(dot(frame.place(toScreen(there), other) - at, normal)) / slack;
            const float weight = exp(-off * off) + 1e-4;
            sum += textures[push.raw].SampleLevel(crisp, there, 0).xy * weight;
            weights += weight;
        }
    }
    return sum / max(weights, 1e-4);
}
