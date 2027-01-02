// As passadas da neblina: a luz em cada caixinha, a soma ao longo da vista e a mistura com a cena.
#include "render/shaders/grid.slang"
#include "render/shaders/light.slang"
#include "render/shaders/mist.slang"
#include "render/shaders/noise.slang"

struct Push {
    Frame* frame;
    uint source;  // na soma, a luz de cada caixinha; nas outras, a distância da cena
    uint sunny;   // quanto do ar de cada caixinha está ao sol
    uint beams;   // a correção dos feixes; 0 = não há
};
[[vk::push_constant]] Push push;

struct Varying {
    float4 position : SV_Position;
    float2 uv;
};

[shader("vertex")]
Varying mistVertex(uint vertex : SV_VulkanVertexID) {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return { float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1), uv };
}

// A cor e quanto o ar apaga por metro.
float4 airAt(Frame* frame, float3 at) {
    Mist* mist = frame.mist;
    float thick = mist.thick * saturate((mist.top - at.y) / mist.fade);
    float3 color = mist.color * thick;
    for (uint i = 0; i < mist.count; ++i) {
        const Fog fog = mist.fogs[i];
        const float3 path = at - fog.at;
        const float3 inside = abs(float3(dot(path, fog.right), dot(path, fog.up), dot(path, fog.forward)));
        const float3 rim = saturate((1 - inside) / fog.edge);
        const float here = fog.thick * smoothstep(0, 1, rim.x) * smoothstep(0, 1, rim.y) * smoothstep(0, 1, rim.z);
        color += fog.color * here;
        thick += here;
    }
    if (thick <= 1e-6) return 0;
    if (mist.patches > 0) {
        const float3 p = (at - mist.wind * frame.time) / mist.patchSize;
        const float share = lerp(1, smoothstep(0.35, 0.75, layers(frame.noise, p)) * 2, mist.patches);
        color *= share;
        thick *= share;
    }
    return float4(color / max(thick, 1e-6), thick);
}

// Quanto da luz passa por um lugar do ar, com uma leitura só: a soma dos quadros a suaviza.
float reached(uint atlas, ShadowView view, float3 at) {
    const float4 clip = view.matrix.apply(at);
    if (clip.w <= 0) return 1;
    const float3 p = clip.xyz / clip.w;
    if (any(abs(p.xy) > 1) || p.z <= 0 || p.z >= 1) return 1;
    const float2 uv = view.tile.xy + float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5) * view.tile.zw;
    return textures[atlas].SampleCmpLevelZero(shadow, uv, p.z);
}
float sunInAir(Frame* frame, float3 at) {
    for (uint i = 0; i < 4; ++i) {
        const float3 p = frame.views[i].matrix.apply(at).xyz;
        if (max(abs(p.x), abs(p.y)) < 0.98 && p.z > 0) return reached(frame.sunShadow, frame.views[i], at);
    }
    return 1;
}
float3 lampsInAir(Frame* frame, float4 now, float3 at) {
    const uint words = (frame.lampCount + 31) / 32;
    if (words == 0) return 0;
    const uint first = clusterOf(frame, now) * words;
    float3 sum = 0;
    for (uint w = 0; w < words; ++w) {
        for (uint left = frame.clusters[first + w]; left != 0; left &= left - 1) {
            const Lamp lamp = frame.lamps[w * 32 + firstbitlow(left)];
            const float3 path = lamp.at - at;
            const float far = length(path);
            if (far >= lamp.reach) continue;
            const float edge = saturate(1 - pow(far / lamp.reach, 4));
            // Uma caixinha é larga: bem ao lado da lâmpada, a luz não cresce sem fim.
            float3 light = lamp.light * (0.25 * edge * edge / (far * far + 0.15));
            if (lamp.firstView != noShadow) light *= reached(frame.lampShadow, frame.views[lamp.firstView + faceOf(-path)], at);
            sum += light;
        }
    }
    return sum;
}

// Olhando para o sol a neblina brilha mais que de costas para ele (Henyey-Greenstein).
float phaseOf(Frame* frame, float3 ray) {
    const float g = frame.mist.forward, toward = dot(ray, frame.sunFrom.xyz);
    return (1 - g * g) / pow(max(1 + g * g - 2 * g * toward, 1e-3), 1.5);
}

// O que há em cada caixinha.
struct Air {
    float4 light : SV_Target0;  // a luz, e no alfa o quanto apaga por metro
    float2 sunny : SV_Target1;  // quanto do ar está ao sol: a espessura dele, por metro
};

// Uma caixinha: a luz que ela espalha por metro e quanto apaga por metro.
[shader("fragment")]
Air mistFragment(Varying in) {
    Frame* frame = push.frame;
    Mist* mist = frame.mist;
    const uint2 pixel = uint2(in.position.xy);
    const uint2 tile = pixel / mistSize.xy;
    const float slice = float(tile.y * mistTiles.x + tile.x);
    const uint2 cell = pixel % mistSize.xy;
    // O mesmo lugar no quadro anterior.
    const float2 uv = (float2(cell) + 0.5) / float2(mistSize.xy), screen = float2(uv.x * 2 - 1, 1 - uv.y * 2);
    const float3 center = frame.inAir(screen, mistAhead(mist, (slice + 0.5) / float(mistSize.z)));
    const float4 p = frame.past.clip.apply(center);
    const float2 before = float2(p.x / p.w * 0.5 + 0.5, 0.5 - p.y / p.w * 0.5);
    const float then = mistShare(frame.past.mist, dot(center - frame.past.eye.xyz, frame.past.forward.xyz));
    const bool known = mist.before != 0 && p.w > 0 && all(before >= 0) && all(before <= 1) && then >= 0 && then <= 1;
    Air old = { 0, 0 };
    if (known) old = { mistRead(mist.before, before, then, true), mistRead(mist.sunnyBefore, before, then, true).x };
    // Em uma tela rápida, metade das fatias só repete o que já se sabia.
    if (known && frame.quick != 0 && mist.part <= 0.05 && ((uint(slice) + mist.turn) & 1) != 0) return old;
    const float3 noise = frac(float3(pattern(cell), pattern(cell.yx + uint2(1, 2)), pattern(cell + uint2(2, 1))) + float(mist.turn) * float3(0.7549, 0.5698, 0.8191));
    const float2 spot = (float2(cell) + noise.xy) / float2(mistSize.xy);
    const float deep = mistAhead(mist, (slice + noise.z) / float(mistSize.z));
    const float4 air = airAt(frame, frame.inAir(float2(spot.x * 2 - 1, 1 - spot.y * 2), deep));
    // Uma caixinha que atravessa uma parede vale pela luz do lado de cá: a de dentro da parede faria listras.
    const float depth = textures[push.source].SampleLevel(crisp, spot, 0).r;
    const float wall = depth > 0 ? frame.ahead(depth) : 1e6;
    const float3 at = frame.inAir(float2(spot.x * 2 - 1, 1 - spot.y * 2), min(deep, wall - 0.02 - 0.005 * abs(wall)));
    float4 now = 0;
    float sunny = 0;
    if (air.a > 1e-6) {
        const float3 ray = frame.eye.w > 0 ? normalize(at - frame.eye.xyz) : normalize(frame.forward.xyz);
        sunny = sunInAir(frame, at) * air.a;
        float3 light = frame.sunLight.xyz * (0.25 * phaseOf(frame, ray) * sunny / air.a);
        // Uma direção por quadro. Todas somadas dão a luz que chega de todo lado.
        const float2 way = frac(noise.yz * 5 + noise.x);
        const float up = way.x * 2 - 1, around = way.y * 6.2831853, wide = sqrt(1 - up * up);
        const float3 dir = float3(cos(around) * wide, up, sin(around) * wide);
        const float4 cone = frame.bounce > 0 ? alongCone(frame, frame.grid.atlas, at, 0, dir, 1, noise.z) : float4(0, 0, 0, 1);
        light += lerp(openLight(frame, dir), cone.rgb + openLight(frame, dir) * cone.a, frame.bounce);
        light += lampsInAir(frame, frame.clip.apply(at), at);
        now = float4(light * air.rgb * air.a, air.a);
    }
    const Air fresh = { now, sunny };
    if (!known) return fresh;
    return { lerp(old.light, now, mist.part), lerp(old.sunny, float2(sunny), mist.part) };
}

// A média com as vizinhas. O sorteio se repete a cada quatro caixinhas, e estes pesos (metade, um, um, um, metade) o anulam.
[shader("fragment")]
Air mistCalmFragment(Varying in) {
    const uint2 pixel = uint2(in.position.xy);
    const float2 corner = float2(pixel / mistSize.xy * mistSize.xy), cell = float2(pixel % mistSize.xy) + 0.5;
    Air sum = { 0, 0 };
    for (int i = 0; i < 9; ++i) {
        const int2 side = int2(i % 3 - 1, i / 3 - 1);
        // Entre dois pontos, uma leitura vale pelos dois.
        const float2 near = clamp(cell + float2(side) * 1.3333333, 0.5, float2(mistSize.xy) - 0.5);
        const float weight = (side.x == 0 ? 0.25 : 0.375) * (side.y == 0 ? 0.25 : 0.375);
        const float2 spot = (corner + near) / float2(mistSize.xy * mistTiles);
        sum.light += textures[push.source].SampleLevel(smooth, spot, 0) * weight;
        sum.sunny += textures[push.sunny].SampleLevel(smooth, spot, 0).xy * weight;
    }
    return sum;
}

// Da câmera até o fim de cada fatia: a luz somada e quanto do que está atrás ainda passa.
[shader("fragment")]
float4 mistSumFragment(Varying in) : SV_Target {
    Frame* frame = push.frame;
    Mist* mist = frame.mist;
    const uint2 pixel = uint2(in.position.xy);
    const uint2 tile = pixel / mistSize.xy, cell = pixel % mistSize.xy;
    const uint last = tile.y * mistTiles.x + tile.x;
    const float2 screen = float2((float(cell.x) + 0.5) / float(mistSize.x) * 2 - 1, 1 - (float(cell.y) + 0.5) / float(mistSize.y) * 2);
    // As fatias são retas, e o caminho até a beirada da tela é mais comprido.
    const float slant = frame.eye.w > 0 ? length(frame.ray(screen)) : 1;
    float3 light = 0;
    float left = 1;
    for (uint slice = 0; slice <= last; ++slice) {
        const uint2 corner = uint2(slice % mistTiles.x, slice / mistTiles.x) * mistSize.xy;
        const float4 here = textures[push.source].Load(int3(corner + cell, 0));
        const float along = (mistAhead(mist, float(slice + 1) / float(mistSize.z)) - mistAhead(mist, float(slice) / float(mistSize.z))) * slant;
        const float passes = exp(-here.a * along);
        light += here.rgb * ((1 - passes) / max(here.a, 1e-6) * left);
        left *= passes;
    }
    return float4(light, left);
}

// Uma caixinha é larga e soma vários quadros: nela, um feixe fino se dissolve, e o de algo que passa deixa rastro. Aqui, a
// sombra do sol é lida ao longo da vista de cada ponto, e fica só a diferença para o que as caixinhas dizem.
[shader("fragment")]
float4 beamsFragment(Varying in) : SV_Target {
    Frame* frame = push.frame;
    Mist* mist = frame.mist;
    const int steps = frame.quick != 0 ? 26 : 40;
    const float depth = textures[push.source].SampleLevel(crisp, in.uv, 0).r;
    const float ahead = depth > 0 ? frame.ahead(depth) : 1e4;
    const float end = saturate(mistShare(mist, min(ahead, mist.far)));
    const float2 screen = float2(in.uv.x * 2 - 1, 1 - in.uv.y * 2);
    const float slant = frame.eye.w > 0 ? length(frame.ray(screen)) : 1;
    const float3 ray = frame.eye.w > 0 ? normalize(frame.ray(screen)) : normalize(frame.forward.xyz);
    // Vizinhos sorteiam valores bem diferentes: a média de poucos já é lisa (Jimenez, 2014).
    const float2 cell = in.position.xy + 5.588238 * float(mist.turn % 64);
    const float noise = frac(52.9829189 * frac(dot(cell, float2(0.06711056, 0.00583715))));
    float3 sum = 0;
    float left = 1, before = mistAhead(mist, 0);
    for (int i = 0; i < steps; ++i) {
        const float share = end * (float(i) + frac(noise + float(i) * 0.61803)) / float(steps);  // sem repetir o passo
        const float edge = mistAhead(mist, end * float(i + 1) / float(steps));
        const float along = (edge - before) * slant;
        before = edge;
        const float3 at = frame.inAir(screen, mistAhead(mist, share));
        const float4 air = airAt(frame, at);
        const float said = mistRead(push.sunny, in.uv, share, true).x;
        if (air.a <= 1e-6 && said <= 1e-6) continue;
        const float passes = exp(-air.a * along);
        const float there = air.a > 1e-6 ? sunInAir(frame, at) * air.a : 0;
        sum += (air.a > 1e-6 ? air.rgb : mist.color) * ((there - said) * left * (air.a > 1e-6 ? (1 - passes) / air.a : along));
        left *= passes;
    }
    return float4(frame.sunLight.xyz * (0.25 * phaseOf(frame, ray)) * sum, min(ahead, 6e4));
}

// A correção em volta deste ponto, só de quem está à mesma distância.
float3 beamsAt(float2 uv, float ahead) {
    const float2 size = sizeOf(push.beams);
    const float2 middle = (floor(uv * size) + 0.5) / size;
    float4 sum = 0;
    for (int i = 0; i < 25; ++i) {
        const float4 near = textures[push.beams].SampleLevel(crisp, middle + float2(i % 5 - 2, i / 5 - 2) / size, 0);
        const float2 off = (middle + float2(i % 5 - 2, i / 5 - 2) / size - uv) * size;
        sum += float4(near.rgb, 1) * (exp(-abs(near.a - ahead) / (ahead * 0.05 + 0.05)) * exp(-dot(off, off) * 0.22) + 1e-5);
    }
    return sum.rgb / sum.a;
}

[shader("fragment")]
float4 mistMixFragment(Varying in) : SV_Target {
    Frame* frame = push.frame;
    Mist* mist = frame.mist;
    const float depth = textures[push.source].SampleLevel(crisp, in.uv, 0).r;
    const float ahead = depth > 0 ? frame.ahead(depth) : (frame.eye.w > 0 ? 1e5 : mist.far);
    float4 air = mistUntil(frame, in.uv, ahead);
    if (push.beams != 0) air.rgb = max(air.rgb + beamsAt(in.uv, min(ahead, 1e4)), 0);
    if (ahead > mist.far && frame.eye.w > 0) {
        // Além da última fatia, a mesma neblina sem sombras, feita em uma conta só.
        const float3 ray = frame.ray(float2(in.uv.x * 2 - 1, 1 - in.uv.y * 2));
        const float3 from = frame.eye.xyz + ray * mist.far;
        const float slope = ray.y / length(ray);
        const float room = max(mist.top - mist.fade * 0.5 - from.y, 0);
        const float along = min((min(ahead, 1e4) - mist.far) * length(ray), slope > 1e-4 ? room / slope : (room > 0 ? 1e4 : 0));
        const float passes = exp(-mist.thick * along);
        const float3 light = frame.sunLight.xyz * (0.25 * phaseOf(frame, normalize(ray))) + (ambient(frame, float3(0, 1, 0)) + ambient(frame, float3(0, -1, 0))) * 0.5;
        air.rgb += light * mist.color * ((1 - passes) * air.a);
        air.a *= passes;
    }
    return float4(air.rgb, 1 - air.a);
}
