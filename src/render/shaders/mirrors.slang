// Os reflexos: cada ponto polido segue um raio pela tela e, onde ela não sabe responder, pelos blocos e pelo céu.
#include "render/shaders/around.slang"
#include "render/shaders/mirror.slang"
#include "render/shaders/trace.slang"

struct Push {
    Frame* frame;
    uint depth;
    uint normals;  // já com o relevo
    uint coat;     // a raiz da cor que volta de frente e, no alfa, o polimento; 0 = não reflete
    uint light;    // a cena iluminada, ainda sem reflexos
    uint raw;      // só na soma: o que cada ponto viu
};
[[vk::push_constant]] Push push;

struct Varying {
    float4 position : SV_Position;
    float2 uv;
};

[shader("vertex")]
Varying mirrorVertex(uint vertex : SV_VulkanVertexID) {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return { float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1), uv };
}

float3 calmed(float3 c) { return c / (1 + max(c.r, max(c.g, c.b))); }
float depthAt(float2 uv) { return textures[push.depth].SampleLevel(crisp, uv, 0).r; }

[shader("fragment")]
float4 mirrorFragment(Varying in) : SV_Target {
    const float4 coat = textures[push.coat].SampleLevel(crisp, in.uv, 0);
    const float depth = depthAt(in.uv);
    if (coat.a <= 0 || depth <= 0) discard;
    Frame* frame = push.frame;
    const float3 at = frame.place(toScreen(in.uv), depth);
    const float3 normal = unfolded(textures[push.normals].SampleLevel(crisp, in.uv, 0).xy);
    const float3 toEye = frame.eye.w > 0 ? normalize(frame.eye.xyz - at) : -normalize(frame.forward.xyz);
    const float rough = 1 - coat.a;
    const uint2 cell = uint2(in.position.xy);
    const float3 share = returned(coat.rgb * coat.rgb, rough, saturate(dot(normal, toEye)));
    const float worth = max(share.r, max(share.g, share.b));
    // O bem fosco vê de tudo um pouco: é a luz rebatida, que já está pronta. Quando pouco do reflexo chega ao olho, como em
    // madeira ou pedra vistas de frente, ela já engana com menos aspereza, e poupa os raios.
    const float strong = any(frame.solids != 0) ? smoothstep(0.05, 0.2, worth) : 1;
    const float dull = frame.bounced != 0 ? smoothstep(lerp(0.32, 0.6, strong), lerp(0.47, 0.75, strong), rough) : 0;
    const float3 around = dull > 0 ? textures[frame.bounced].SampleLevel(smooth, in.uv, 0).rgb : 0;
    if (dull >= 1) return float4(around, 1);
    // No que é um pouco fosco, metade dos pontos segue um raio a cada quadro; a soma usa os vizinhos.
    if (frame.hard == 0 && rough > 0.25 && ((cell.x / 2 + cell.y / 2 + uint(frame.turn)) & 1) != 0) return 0;
    float2 noise = 0.5;
    float3 half = normal;
    if (frame.hard == 0) {
        noise = frac(float2(scattered(cell), scattered(cell.yx + uint2(17, 43))) + frame.turn * float2(0.7549, 0.5698));
        // Cada ponto sorteia um dos espelhinhos de que a superfície é feita (GGX), sem os mais tortos.
        const float a = rough * rough;
        const float u = noise.x * 0.8;
        const float c = sqrt((1 - u) / (1 + (a * a - 1) * u));
        const float s = sqrt(max(1 - c * c, 0));
        float3 side, along;
        sidesOf(normal, side, along);
        half = side * (s * cos(noise.y * 6.2831853)) + along * (s * sin(noise.y * 6.2831853)) + normal * c;
    }
    float3 dir = reflect(-toEye, half);
    if (dot(dir, normal) < 0.02) dir = reflect(-toEye, normal);
    dir = normalize(dir + normal * max(0.02 - dot(dir, normal), 0));
    float3 seen = 0;
    float sure = 0;
    // A busca pela tela supõe a grossura das coisas e erra na beira delas; o raio, que não supõe, a dispensa.
    const float guess = smoothstep(0.75, 0.55, rough) * (1 - byRays(frame, rough, worth));
    if (guess > 0) {
        const float3 hit = alongScreen(frame, push.depth, push.normals, at + normal * (0.01 + 0.002 * frame.ahead(depth)), dir, frac(noise.x * 5 + noise.y));
        sure = hit.z * guess;
        if (sure > 0) {
            seen = textures[push.light].SampleLevel(smooth, hit.xy, 0).rgb;
            if (rough > 0.25) {
                // Um fosco vê uma mancha, e não um ponto: sem isto, uma fresta clara vira um risco no chão.
                const float2 wide = min(0.02 * rough, 0.15 * distance(hit.xy, in.uv) * rough) * float2(1, sizeOf(push.light).x / sizeOf(push.light).y);
                float3 soft = calmed(seen);
                for (uint k = 0; k < 4; ++k) {
                    const float2 off = float2((k & 1) != 0 ? 1 : -1, (k & 2) != 0 ? 1 : -1) * wide;
                    soft += calmed(textures[push.light].SampleLevel(smooth, hit.xy + off, 0).rgb);
                }
                soft /= 5;
                seen = soft / max(1 - max(soft.r, max(soft.g, soft.b)), 1e-3);
            }
            // O que se vê ali também reflete, e a cena lida ainda não tem isso: basta a luz do ambiente.
            const float4 its = textures[push.coat].SampleLevel(crisp, hit.xy, 0);
            const float3 facing = unfolded(textures[push.normals].SampleLevel(crisp, hit.xy, 0).xy);
            if (its.a > 0) seen += openLight(frame, reflect(dir, facing)) * returned(its.rgb * its.rgb, 1 - its.a, saturate(-dot(facing, dir)));
            const float3 place = frame.place(toScreen(hit.xy), depthAt(hit.xy));
            seen = wetted(frame, at, dir, distance(place, at), 0.02, seen) * sure;
        }
    }
    if (sure < 1) seen += seenAround(frame, push.depth, push.light, at, normal, dir, rough, frac(noise.yx * float2(1, 3) + float2(0, noise.y)), worth) * (1 - sure);
    return float4(lerp(seen, around, dull), 1);
}

float3 bright(float3 c) { return c / max(1 - max(c.r, max(c.g, c.b)), 1e-3); }

// Soma o reflexo à cena: a média dos vizinhos da mesma superfície, tanto maior quanto mais fosca ela é.
[shader("fragment")]
float4 mirrorSumFragment(Varying in) : SV_Target {
    const float4 coat = textures[push.coat].SampleLevel(crisp, in.uv, 0);
    const float depth = depthAt(in.uv);
    if (coat.a <= 0 || depth <= 0) discard;
    Frame* frame = push.frame;
    const float2 size = sizeOf(push.raw);
    const float3 at = frame.place(toScreen(in.uv), depth);
    const float3 normal = unfolded(textures[push.normals].SampleLevel(crisp, in.uv, 0).xy);
    const float3 toEye = frame.eye.w > 0 ? normalize(frame.eye.xyz - at) : -normalize(frame.forward.xyz);
    const float rough = 1 - coat.a;
    const int2 cell = int2(in.position.xy);
    float3 sum = calmed(textures[push.raw].Load(int3(cell, 0)).rgb);
    if (frame.hard == 0 && rough > 0.04) {
        const float slack = 0.02 + frame.ahead(depth) * 0.01;
        // O mais fosco sorteia direções bem abertas: precisa de vizinhos mais longe para acalmar.
        const int stride = rough > 0.35 ? 2 : 1;
        const float reach = smoothstep(0.04, 0.3, rough) * 2.5;
        float weights = 0;
        sum = 0;
        for (int y = -2; y <= 2; ++y) {
            for (int x = -2; x <= 2; ++x) {
                const float2 tent = saturate(reach + 0.5 - abs(float2(x, y)));
                if (tent.x * tent.y <= 0) continue;
                const int2 other = clamp(cell + int2(x, y) * stride, 0, int2(size) - 1);
                const float4 raw = textures[push.raw].Load(int3(other, 0));
                const float2 uv = (float2(other) + 0.5) / size;
                const float off = abs(dot(frame.place(toScreen(uv), depthAt(uv)) - at, normal)) / slack;
                const float same = saturate(dot(normal, unfolded(textures[push.normals].Load(int3(other, 0)).xy)));
                const float weight = raw.a * (exp(-off * off) * pow(same, 16) + 1e-5) * tent.x * tent.y;
                sum += calmed(raw.rgb) * weight;
                weights += weight;
            }
        }
        sum /= max(weights, 1e-6);
    }
    float3 color = bright(sum) * returned(coat.rgb * coat.rgb, rough, saturate(dot(normal, toEye)));
    color *= 1 - frame.veil(at);
    return float4(color, 0);
}
