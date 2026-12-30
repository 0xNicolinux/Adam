// O reflexo procurado na própria tela.
#ifndef TRACE
#define TRACE
#include "render/shaders/scene.slang"

float2 toScreen(float2 uv) { return float2(uv.x * 2 - 1, 1 - uv.y * 2); }

// Anda pela tela atrás do primeiro lugar em que o raio passa por trás de algo. Devolve onde e, em z, a certeza.
float3 alongScreen(Frame* frame, uint depths, uint normals, float3 from, float3 dir, float noise) {
    float reach = 60;
    if (frame.eye.w > 0) {
        // Para antes de passar pela câmera.
        const float closing = -dot(dir, frame.forward.xyz);
        if (closing > 0) reach = min(reach, (dot(from - frame.eye.xyz, frame.forward.xyz) - frame.eye.w * 2) / closing);
    }
    if (reach <= 0) return 0;
    const float4 a = frame.onScreen(from), b = frame.onScreen(from + dir * reach);
    // Depois da divisão, uma reta na cena é uma reta na tela, e a profundidade também anda por igual.
    const float3 first = float3(a.x / a.w * 0.5 + 0.5, 0.5 - a.y / a.w * 0.5, a.z / a.w);
    const float3 path = float3(b.x / b.w * 0.5 + 0.5, 0.5 - b.y / b.w * 0.5, b.z / b.w) - first;
    const float2 room = select(path.xy > 0, 1 - first.xy, -first.xy) / select(abs(path.xy) < 1e-7, 1e-7, path.xy);
    const float last = min(1, min(room.x, room.y));
    static const uint steps = 40;
    float before = 0;
    for (uint i = 0; i < steps; ++i) {
        const float share = (float(i) + noise) / float(steps);
        const float t = share * lerp(share, 1, 0.3) * last;
        const float3 p = first + path * t;
        const float there = textures[depths].SampleLevel(crisp, p.xy, 0).r;
        if (there <= p.z || there <= 0) {
            before = t;
            continue;
        }
        const float was = frame.ahead((first + path * before).z), now = frame.ahead(p.z);
        // Por trás de algo fino o raio passa: a tela não diz a grossura das coisas.
        if (now - frame.ahead(there) > 0.15 + 0.02 * now + 1.5 * abs(now - was)) {
            before = t;
            continue;
        }
        float low = before, high = t;
        for (uint k = 0; k < 6; ++k) {
            const float middle = (low + high) / 2;
            const float3 q = first + path * middle;
            if (textures[depths].SampleLevel(crisp, q.xy, 0).r > q.z) high = middle;
            else low = middle;
        }
        const float3 hit = first + path * high;
        if (abs(frame.ahead(textures[depths].SampleLevel(crisp, hit.xy, 0).r) - frame.ahead(hit.z)) > 0.1 + 0.015 * now) {
            before = t;
            continue;
        }
        // As costas do que ela mostra não estão na tela.
        const float3 facing = unfolded(textures[normals].SampleLevel(crisp, hit.xy, 0).xy);
        if (dot(facing, dir) > 0.1) return 0;
        const float2 rim = min(hit.xy, 1 - hit.xy);
        return float3(hit.xy, smoothstep(0, 0.08, min(rim.x, rim.y)));
    }
    return 0;
}

// O que água aberta reflete, de longe: margens, morros e montanhas. Uma busca curta, que vai até onde a vista alcança.
// water: a que distância da câmera a água está. O que passa na frente dela não conta: a tela não mostra atrás. Nem o próprio
// fundo, que a tela ainda mostra sem a água por cima: nada abaixo dela se reflete nela.
float3 alongWater(Frame* frame, uint depths, float3 from, float3 dir, float water, float noise) {
    float reach = clamp(water * 4, 60, 6000);
    if (frame.eye.w > 0) {
        const float closing = -dot(dir, frame.forward.xyz);
        if (closing > 0) reach = min(reach, (dot(from - frame.eye.xyz, frame.forward.xyz) - frame.eye.w * 2) / closing);
    }
    if (reach <= 0) return 0;
    const float4 a = frame.onScreen(from), b = frame.onScreen(from + dir * reach);
    const float3 first = float3(a.x / a.w * 0.5 + 0.5, 0.5 - a.y / a.w * 0.5, a.z / a.w);
    const float3 path = float3(b.x / b.w * 0.5 + 0.5, 0.5 - b.y / b.w * 0.5, b.z / b.w) - first;
    const float2 room = select(path.xy > 0, 1 - first.xy, -first.xy) / select(abs(path.xy) < 1e-7, 1e-7, path.xy);
    const float last = min(1, min(room.x, room.y)), level = frame.unrounded(from).y - 0.3;
    static const uint steps = 14;
    float before = 0;
    for (uint i = 0; i < steps; ++i) {
        const float share = (float(i) + noise) / float(steps);
        const float t = share * lerp(share, 1, 0.4) * last;
        const float3 p = first + path * t;
        const float there = textures[depths].SampleLevel(crisp, p.xy, 0).r;
        if (there <= p.z || there <= 0 || frame.ahead(there) < water * 0.9 || frame.unrounded(frame.place(toScreen(p.xy), there)).y < level) {
            before = t;
            continue;
        }
        float low = before, high = t;
        for (uint k = 0; k < 4; ++k) {
            const float middle = (low + high) / 2;
            const float3 q = first + path * middle;
            if (textures[depths].SampleLevel(crisp, q.xy, 0).r > q.z) high = middle;
            else low = middle;
        }
        const float2 hit = first.xy + path.xy * high;
        // Passar por trás de algo não é bater nele: um avião no caminho viraria uma cortina esticada até a beira da tela.
        const float ray = frame.ahead(first.z + path.z * high), found = frame.ahead(textures[depths].SampleLevel(crisp, hit, 0).r);
        const float fine = abs(frame.ahead(first.z + path.z * high) - frame.ahead(first.z + path.z * low));
        if (ray - found > max(max(0.4, fine * 3), (found - 100) * 0.12)) {
            before = t;
            continue;
        }
        const float2 rim = min(hit, 1 - hit);
        return float3(hit, smoothstep(0, 0.08, min(rim.x, rim.y)));
    }
    return 0;
}

#endif
