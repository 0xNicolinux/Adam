// Nuvens com volume, percorridas em passos: dá para voar por dentro. São calculadas em metade do lado e levadas à cena.
#include "render/shaders/noise.slang"
#include "render/shaders/scene.slang"
#include "render/shaders/sheet.slang"

struct Push {
    Frame* frame;
    uint depth;
    uint volume;   // os tufos, em fatias lado a lado
    uint weather;  // onde há nuvem
    uint clouds;   // as calculadas em metade do lado
    uint away;     // e a que distância elas estão
};
[[vk::push_constant]] Push push;

struct Varying {
    float4 position : SV_Position;
    float2 uv;
};

[shader("vertex")]
Varying cloudVertex(uint vertex : SV_VulkanVertexID) {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return { float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1), uv };
}

// O volume: 96 fatias de 96 por 96, cada uma com uma beirada que repete o outro lado. Iguais em passes/clouds.cpp.
static const int side = 96, across = 10;
static const float reach = 4200;  // daqui em diante, só a foto do céu

float valueAt(float3 p, int wrap, int seed) {
    const int3 c = int3(floor(p));
    const float3 f = p - float3(c), w = f * f * f * (f * (f * 6 - 15) + 10);
    float sum = 0;
    for (int i = 0; i < 8; ++i) {
        const int3 off = int3(i & 1, (i >> 1) & 1, i >> 2);
        const float3 part = lerp(1 - w, w, float3(off));
        sum += dice(((c + off) % wrap + wrap) % wrap + int3(0, 0, seed * 977)) * part.x * part.y * part.z;
    }
    return sum;
}
// 1 no centro de cada bola, 0 entre elas.
float ballsAt(float3 p, int wrap, int seed) {
    const int3 c = int3(floor(p));
    float best = 9;
    for (int i = 0; i < 27; ++i) {
        const int3 cell = c + int3(i % 3, (i / 3) % 3, i / 9) - 1;
        const int3 own = (cell % wrap + wrap) % wrap + int3(0, 0, seed * 131);
        const float3 off = float3(cell) + float3(dice(own), dice(own + int3(0, 7001, 0)), dice(own + int3(0, 15013, 0))) - p;
        best = min(best, dot(off, off));
    }
    return 1 - min(1, sqrt(best));
}
float2 puffAt(float3 p) {
    float soft = 0, size = 0.55;
    for (int i = 0; i < 4; ++i) {
        soft += size * valueAt(p * float(4 << i), 4 << i, i + 40);
        size *= 0.5;
    }
    const float balls = ballsAt(p * 4, 4, 1) * 0.625 + ballsAt(p * 8, 8, 2) * 0.25 + ballsAt(p * 16, 16, 3) * 0.125;
    const float fine = ballsAt(p * 6, 6, 4) * 0.6 + ballsAt(p * 12, 12, 5) * 0.4;
    // Um ruído suave inchado por bolas: massas redondas, com vãos.
    return saturate(float2((soft - (balls - 1) * 0.5 - 0.28) / 1.05, fine));
}

// Vermelho e verde são esta fatia; azul e alfa, a seguinte: uma leitura só mistura as duas.
[shader("fragment")]
float4 volumeFragment(Varying in) : SV_Target {
    const int2 pixel = int2(in.position.xy), tile = pixel / (side + 2);
    const int slice = tile.y * across + tile.x;
    const float2 at = (float2(pixel % (side + 2)) - 0.5) / float(side);
    return float4(puffAt(frac(float3(at, float(slice) / float(side)) + 1)), puffAt(frac(float3(at, float(slice + 1) / float(side)) + 1)));
}
// Dois ruídos largos que se repetem.
[shader("fragment")]
float4 weatherFragment(Varying in) : SV_Target {
    float2 sum = 0;
    float size = 0.5;
    for (int i = 0; i < 6; ++i) {
        const int wrap = 5 << i;
        sum += size * float2(valueAt(float3(in.uv * float(wrap), 0.5), wrap, i), valueAt(float3(in.uv * float(wrap), 0.5), wrap, i + 20));
        size *= 0.5;
    }
    return float4(saturate((sum - 0.5) * 1.5 + 0.5), 0, 1);
}

float2 puffRead(float3 p) {
    p = frac(p) * float(side);
    const float slice = min(floor(p.z), float(side - 1));
    const float2 tile = float2(uint(slice) % uint(across), uint(slice) / uint(across));
    const float2 uv = (tile * float(side + 2) + 1 + p.xy) / float2(float(across) * float(side + 2));
    const float4 both = textures[push.volume].SampleLevel(smooth, uv, 0);
    return lerp(both.xy, both.zw, p.z - slice);
}

// Quanto a nuvem apaga por metro. fine some aos poucos com a distância, para a troca não riscar o céu.
float thickAt(Frame* frame, float3 p, float fine) {
    const float up = (frame.unrounded(p).y - frame.sheet.x) / (frame.sheet.y - frame.sheet.x);
    if (up <= 0 || up >= 1) return 0;
    const float size = frame.sheetTint.w;
    const float3 drift = frame.sheetWind.xyz * frame.time;
    const float cover = coverAt(frame, push.weather, p.xz);
    if (cover <= 0) return 0;
    const float rounded = smoothstep(0, 0.12, up) * smoothstep(1, 0.25 + 0.55 * cover, up);
    float thick = saturate(puffRead((p - drift).xzy / (150 * size)).x * 1.25 - (1 - cover * rounded) * 0.98);
    if (fine > 0 && thick > 0) {
        const float frayed = puffRead((p - drift * 1.4).xzy / (31 * size)).y;
        thick = saturate(thick - lerp(0.55, 1 - frayed, fine) * 0.32 * (1 - thick));
    }
    return thick * frame.sheet.w;
}

float phase(float toward, float g) { return (1 - g * g) / (12.566371 * pow(1 + g * g - 2 * g * toward, 1.5)); }

struct Seen {
    float4 light : SV_Target0;  // já multiplicada pelo quanto cobre
    float2 away : SV_Target1;
};

// A profundidade que um ponto da metade do lado representa. O meio dele cai entre quatro pontos da cena: ler por uv daria um
// aqui e outro ali, e a nuvem de trás de uma folha passaria por dela.
float depthAt(int2 cell) {
    return textures[push.depth].Load(int3(min(cell * 2, int2(sizeOf(push.depth)) - 1), 0)).r;
}

// O trecho do olhar dentro da camada, até o que está a wall metros. Falso: ele não chega a ela.
bool within(Frame* frame, float3 dir, float wall, out float from, out float to) {
    from = 1;
    to = min(wall, reach);
    const float bow = dot(dir.xz, dir.xz) * frame.bend * 0.5;
    if (bow > 0) {
        const float top = frame.eye.y - frame.sheet.y, base = frame.eye.y - frame.sheet.x;
        const float enters = top > 0 ? crossing(top, dir.y, bow) : base < 0 ? crossing(base, dir.y, bow) : 0;
        // De cima, um olhar de raspão entra e sai pelo alto da camada, sem chegar à base.
        const float over = top > 0 ? (sqrt(max(dir.y * dir.y - 4 * bow * top, 0)) - dir.y) / (2 * bow) : crossing(top, dir.y, bow);
        from = max(from, enters);
        to = min(to, base > 0 ? min(over, crossing(base, dir.y, bow)) : over);
    } else if (abs(dir.y) > 1e-4) {
        const float a = (frame.sheet.x - frame.eye.y) / dir.y, b = (frame.sheet.y - frame.eye.y) / dir.y;
        from = max(from, min(a, b));
        to = min(to, max(a, b));
    } else if (frame.eye.y < frame.sheet.x || frame.eye.y > frame.sheet.y) return false;
    return from < to;
}

// O que há de nuvem até o que está em uv, a depth de profundidade. pixel sorteia onde caem os passos.
Seen cloudsUpTo(float2 uv, uint2 pixel, float depth) {
    Frame* frame = push.frame;
    const Seen nothing = { float4(0), float2(reach, 0) };
    const float2 screen = float2(uv.x * 2 - 1, 1 - uv.y * 2);
    const float3 dir = normalize(frame.ray(screen));
    const float wall = depth > 0 ? distance(frame.place(screen, depth), frame.eye.xyz) : 1e6;
    float from, to;
    if (!within(frame, dir, wall, from, to)) return nothing;
    // Razão áurea no tempo: os quadros vizinhos preenchem o passo por igual.
    const float jitter = frac(pattern(pixel) + 0.61803399 * frame.turn);
    const float toward = dot(dir, frame.sunFrom.xyz);
    const float bright = lerp(phase(toward, 0.72), phase(toward, -0.18), 0.55);
    const float3 above = ambient(frame, float3(0, 1, 0)), below = ambient(frame, float3(0, 0.1, 0));
    const float3 sun = frame.sunLight.xyz * 3;
    const int steps = int(frame.sheetWind.w);
    const float near = max(from, 4), ratio = max(to / near, 1.001);
    const bool growing = from < 4 || to / from > 1.5;
    const float size = frame.sheetTint.w;
    float3 sum = 0;
    float left = 1, far = 0, weights = 0;
    for (int i = 0; i < steps && left > 0.02; ++i) {
        const float u = (float(i) + jitter) / float(steps);
        const float t = growing ? near * pow(ratio, u) : from + (to - from) * u;
        const float along = growing ? t * (pow(ratio, 1 / float(steps)) - 1) : (to - from) / float(steps);
        const float3 p = frame.eye.xyz + dir * t;
        const float thick = thickAt(frame, p, 1 - smoothstep(500, 1100, t));
        if (thick <= frame.sheet.w * 0.004) continue;
        float shade = 0;
        for (int j = 0; j < 4; ++j) {
            const float hop = 5 * size * (1 + 0.8 * float(j));
            shade += thickAt(frame, p + frame.sunFrom.xyz * hop * (float(j) + 0.5), 0) * hop;
        }
        const float up = saturate((frame.unrounded(p).y - frame.sheet.x) / (frame.sheet.y - frame.sheet.x));
        // A luz que rebate várias vezes dentro da nuvem, em oitavas (Wrenninge).
        float lit = exp(-shade) * bright * 4 + exp(-shade * 0.35) * 0.42 * lerp(bright, 0.08, 0.5) * 4 + exp(-shade * 0.1) * 0.1;
        lit *= lerp(1, 1 - exp(-thick * 14), 0.45);
        const float3 color = (sun * lit * 0.62 + lerp(below, above, up) * lerp(0.2, 1, up * up)) * frame.sheetTint.xyz;
        const float share = left * (1 - exp(-thick * along));
        sum += share * color;
        far += share * t;
        weights += share;
        left *= exp(-thick * along);
    }
    const float cover = 1 - left;
    if (cover < 0.003) return nothing;
    far /= max(weights, 1e-4);
    const float3 seen = throughAir(frame, sum / cover, frame.eye.xyz + dir * far);
    return { float4(seen * cover, cover) * (1 - smoothstep(reach * 0.7, reach, far)), float2(far, 0) };
}

[shader("fragment")]
Seen cloudFragment(Varying in) {
    return cloudsUpTo(in.uv, uint2(in.position.xy), depthAt(int2(in.position.xy)));
}

struct Mixed {
    float4 light : SV_Target0;
    float4 motion : SV_Target1;
};

// A média de uma janela de 4 por 4, a mesma do sorteio dos passos, que apaga a trama dos passos, só de quem está à mesma distância: senão vaza no contorno.
[shader("fragment")]
Mixed cloudMixFragment(Varying in) {
    Frame* frame = push.frame;
    const float2 size = sizeOf(push.clouds), p = in.uv * size - 0.5;
    const int2 base = int2(floor(p)), last = int2(size) - 1;
    const float depth = textures[push.depth].Load(int3(int2(in.position.xy), 0)).r;
    const float here = min(frame.ahead(depth), reach);
    // O chão visto por baixo delas, e o céu por cima, não têm nuvem na frente: nem procura.
    const float2 screen = float2(in.uv.x * 2 - 1, 1 - in.uv.y * 2);
    const float3 dir = normalize(frame.ray(screen));
    float from, to;
    if (!within(frame, dir, depth > 0 ? distance(frame.place(screen, depth), frame.eye.xyz) : 1e6, from, to)) discard;
    float4 sum = 0;
    float far = 0, weights = 0, alike = 0;
    for (int y = -2; y <= 3; ++y) {
        for (int x = -2; x <= 3; ++x) {
            const int2 cell = clamp(base + int2(x, y), 0, last);
            const float2 off = float2(base + int2(x, y)) - p;
            const float2 inside = saturate(2.5 - abs(off));
            if (inside.x * inside.y <= 0) continue;
            const float there = min(frame.ahead(depthAt(cell)), reach);
            const float same = inside.x * inside.y * exp(-abs(there - here) / (here * 0.04 + 0.5));
            const float weight = same + 1e-4 * inside.x * inside.y;
            alike += same;
            sum += textures[push.clouds].Load(int3(cell, 0)) * weight;
            far += textures[push.away].Load(int3(cell, 0)).x * weight;
            weights += weight;
        }
    }
    // Uma folha entre vãos do céu não tem vizinho à mesma distância, e herdaria a nuvem que está atrás: ela percorre a sua.
    if (alike < 0.7) {
        const Seen own = cloudsUpTo(in.uv, uint2(in.position.xy), depth);
        sum = own.light;
        far = own.away.x;
        weights = 1;
    }
    sum /= weights;
    if (sum.a <= 0) discard;
    // Onde a nuvem manda, o antisserrilhado segue ela, e não o que está atrás.
    const float3 at = frame.eye.xyz + dir * (far / weights);
    const float2 motion = moved(frame.clip.apply(at), frame.past.clip.apply(frame.past.rounded(frame.unrounded(at) - frame.sheetWind.xyz * (frame.time - frame.past.time))));
    const float own = smoothstep(0.4, 0.6, sum.a);
    return { sum, float4(motion * own, 0, own) };
}

// Raios de sol: de cada ponto até o sol, quanto do caminho é céu aberto.
[shader("fragment")]
float4 shaftFragment(Varying in) : SV_Target {
    Frame* frame = push.frame;
    const float4 sun = frame.clip.apply(frame.eye.xyz + frame.sunFrom.xyz * 5000);
    if (sun.w <= 0) discard;
    const float2 to = float2(sun.x / sun.w * 0.5 + 0.5, 0.5 - sun.y / sun.w * 0.5);
    const float3 dir = normalize(frame.ray(float2(in.uv.x * 2 - 1, 1 - in.uv.y * 2)));
    const float near = pow(max(dot(dir, frame.sunFrom.xyz), 0), 10);
    if (near < 0.002) discard;
    static const int steps = 24;
    const float noise = frac(scattered(uint2(in.position.xy)) + 0.61803399 * frame.turn);
    float open = 0;
    for (int i = 0; i < steps; ++i) {
        const float2 uv = lerp(in.uv, to, (float(i) + noise) / float(steps));
        if (any(uv < 0) || any(uv > 1)) open += 0.35;
        else open += textures[push.depth].SampleLevel(crisp, uv, 0).r <= 0 ? 1 : 0;
    }
    return float4(frame.sunLight.xyz * (frame.shafts * near * 0.16 * open / float(steps)), 0);
}
