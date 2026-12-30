// A luz que chega a um ponto, já descontada a sombra.
#ifndef LIGHT
#define LIGHT
#include "render/shaders/noise.slang"
#include "render/shaders/scene.slang"

// Quanto a profundidade muda por ponto da imagem de sombra, em uma superfície reta com essa direção.
float2 slopeOf(ShadowView view, float3 at, float3 p, float3 normal) {
    if (dot(normal, normal) < 0.5) return 0;
    const float3 side = normalize(abs(normal.y) < 0.9 ? cross(normal, float3(0, 1, 0)) : cross(normal, float3(1, 0, 0)));
    const float3 along = cross(normal, side);
    const float4 a = view.matrix.apply(at + side * 0.01), b = view.matrix.apply(at + along * 0.01);
    const float3 u = a.xyz / a.w - p, v = b.xyz / b.w - p;
    const float area = u.x * v.y - u.y * v.x;
    if (a.w <= 0 || b.w <= 0) return 0;
    // De lado para a luz a conta explode, e ela passaria pelo que está logo na frente: a folga para de crescer aos
    // 11 graus.
    const float whole = dot(u.xy, u.xy) + dot(v.xy, v.xy);
    return float2(u.z * v.y - v.z * u.y, v.z * u.x - u.z * v.x) * sign(area) / max(abs(area), whole * 0.2);
}

// Quanto da luz chega: 0 na sombra, 1 fora dela. A borda é a média de 25 leituras.
float lit(uint atlas, ShadowView view, float3 at, float3 normal) {
    const float w = view.matrix.apply(at).w;
    // Afasta o ponto da superfície, para ela não fazer sombra em si mesma.
    const float3 off = at + normal * (view.texel.x * w * 1.6);
    const float4 clip = view.matrix.apply(off);
    if (clip.w <= 0) return 1;
    const float3 p = clip.xyz / clip.w;
    if (any(abs(p.xy) > 1) || p.z <= 0 || p.z >= 1) return 1;
    uint width, height;
    textures[atlas].GetDimensions(width, height);
    const float2 one = 1.0 / float2(width, height);
    const float2 step = one * view.texel.z;
    const float2 low = view.tile.xy + one * 0.5;
    const float2 high = view.tile.xy + view.tile.zw - one * 0.5;
    const float2 center = view.tile.xy + float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5) * view.tile.zw;
    // Cada leitura compara com a profundidade que a superfície teria ali, e não com a do centro.
    const float2 slope = slopeOf(view, off, p, normal) * float2(2, -2) / view.tile.zw;
    float sum = 0;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            const float2 uv = clamp(center + float2(x, y) * step, low, high);
            // Com metade do peso nas pontas, a conta cobre 4 por 4 pontos: os furos da sombra de um vidro somem.
            const float weight = (abs(x) == 2 ? 0.5 : 1) * (abs(y) == 2 ? 0.5 : 1);
            sum += textures[atlas].SampleCmpLevelZero(shadow, uv, p.z + dot(slope, uv - center)) * weight;
        }
    }
    return sum / 16;
}

// A sombra do sol, no alcance mais nítido que contém o ponto. Perto do fim dele, mistura com o seguinte.
float shadowed(Frame* frame, float3 at, float3 normal) {
    for (uint i = 0; i < 4; ++i) {
        const ShadowView view = frame.views[i];
        const float3 p = view.matrix.apply(at).xyz;
        const float edge = max(abs(p.x), abs(p.y));
        if (edge >= 0.97 || p.z <= 0) continue;
        const float here = lit(frame.sunShadow, view, at, normal);
        const float fade = smoothstep(0.85, 0.97, edge);
        if (fade <= 0) return here;
        return lerp(here, i < 3 ? lit(frame.sunShadow, frame.views[i + 1], at, normal) : 1, fade);
    }
    return 1;
}

// As nuvens passando na frente do sol: manchas largas que andam com o vento.
float underClouds(Frame* frame, float3 at) {
    const float dark = frame.airTint.w;
    if (dark <= 0) return 1;
    const float2 p = at.xz + frame.sunFrom.xz / max(frame.sunFrom.y, 0.25) * (180 - at.y) - frame.sheetWind.xz * frame.time * 2;
    const float many = bump(frame.noise, float3(p / 260, 3.5)) * 0.5 + bump(frame.noise, float3(p / 105, 8.5)) * 0.3 + bump(frame.noise, float3(p / 47, 1.5)) * 0.2;
    return 1 - dark * smoothstep(0.46, 0.62, many);
}
float sunlight(Frame* frame, float3 at, float3 normal) {
    return shadowed(frame, at, normal) * underClouds(frame, at);
}

// O brilho das luzes em uma superfície polida, somado aqui. rough 0 = ela não brilha; straight é a cor que volta de frente.
struct Shine {
    float3 toEye;
    float rough;
    float3 straight;
    float3 sum;
};

// Quanto de uma luz volta direto para a câmera (GGX), já com o ângulo da superfície.
float3 glint(Shine shine, float3 normal, float3 toLight) {
    const float3 half = normalize(shine.toEye + toLight);
    const float nl = saturate(dot(normal, toLight)), nv = saturate(dot(normal, shine.toEye)) + 1e-4, nh = saturate(dot(normal, half));
    const float a = shine.rough * shine.rough, a2 = a * a;
    const float d = nh * nh * (a2 - 1) + 1;
    const float mask = 0.5 / (nl * sqrt(nv * nv * (1 - a2) + a2) + nv * sqrt(nl * nl * (1 - a2) + a2) + 1e-4);
    return (a2 / (d * d) * mask * nl) * (shine.straight + (1 - shine.straight) * pow(1 - saturate(dot(half, shine.toEye)), 5));
}

static const uint noShadow = 0xffffffff;

uint faceOf(float3 d) {
    const float3 a = abs(d);
    if (a.x >= a.y && a.x >= a.z) return d.x > 0 ? 0 : 1;
    if (a.y >= a.z) return d.y > 0 ? 2 : 3;
    return d.z > 0 ? 4 : 5;
}

// round vai de 0, uma superfície, a 1, uma nuvem, que recebe luz de todo lado.
float3 fromLamp(Frame* frame, Lamp lamp, float3 at, float3 normal, float round) {
    const float3 path = lamp.at - at;
    const float far = length(path);
    const float facing = lerp(dot(normal, path / max(far, 1e-4)), 0.5, round);
    if (far >= lamp.reach || facing <= 0) return 0;
    // Cai com o quadrado da distância e chega a zero no alcance, sem degrau.
    const float edge = saturate(1 - pow(far / lamp.reach, 4));
    const float fall = edge * edge / (far * far + 0.05);
    const float3 light = lamp.light * (facing * fall);
    if (lamp.firstView == noShadow) return light;
    return light * lit(frame.lampShadow, frame.views[lamp.firstView + faceOf(-path)], at, normal);
}

// Os pedaços da vista, iguais aos de render/lights.cpp.
static const uint3 grid = uint3(16, 9, 24);
static const float firstSlice = 0.5;
static const float slicesPerDouble = 2.4;

// Em que pedaço da vista um ponto está. now é ele na tela, sem o desvio.
uint clusterOf(Frame* frame, float4 now) {
    const uint2 cell = uint2(clamp((now.xy / now.w * 0.5 + 0.5) * float2(grid.xy), 0, float2(grid.xy) - 1));
    const float ahead = frame.eye.w > 0 ? log2(max(now.w, firstSlice) / firstSlice) * slicesPerDouble : 0;
    const uint slice = uint(min(ahead, float(grid.z - 1)));
    return (slice * grid.y + cell.y) * grid.x + cell.x;
}

// A soma das lâmpadas que alcançam o ponto. now é ele na tela, sem o desvio.
float3 fromLamps(Frame* frame, float4 now, float3 at, float3 normal, float round, inout Shine shine) {
    const uint words = (frame.lampCount + 31) / 32;
    if (words == 0) return 0;
    const uint first = clusterOf(frame, now) * words;
    float3 sum = 0;
    for (uint w = 0; w < words; ++w) {
        uint left = frame.clusters[first + w];
        while (left != 0) {
            const uint bit = firstbitlow(left);
            left &= left - 1;
            const Lamp lamp = frame.lamps[w * 32 + bit];
            const float3 light = fromLamp(frame, lamp, at, normal, round);
            sum += light;
            if (shine.rough <= 0) continue;
            const float3 toward = normalize(lamp.at - at);
            shine.sum += light * glint(shine, normal, toward) / max(dot(normal, toward), 1e-3);
        }
    }
    return sum;
}
float3 fromLamps(Frame* frame, float4 now, float3 at, float3 normal, float round) {
    Shine none = { 0, 0, 0, 0 };
    return fromLamps(frame, now, at, normal, round, none);
}

#endif
