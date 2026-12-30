// A água parada e o mar vistos em um reflexo: um raio que a atravessa, sem a passada que a desenha.
#ifndef WET
#define WET
#include "render/shaders/mirror.slang"
#include "render/shaders/pool.slang"
#include "render/shaders/sea.slang"

// O que uma água faz com o que se vê através dela: seen é o que há a meters metros da superfície, e at, o ponto dela.
float3 crossed(Frame* frame, float3 seen, float3 dir, float3 normal, float3 color, float3 left, float veil) {
    const float3 fill = color * (openLight(frame, float3(0, 1, 0)) * 0.75 + frame.sunLight.xyz * (0.35 * saturate(frame.sunFrom.y)));
    const float3 below = lerp(seen * left, fill, veil);
    const float3 up = reflect(dir, normal);
    return lerp(below, skyMirrored(frame, normalize(float3(up.x, abs(up.y), up.z))), returned(0.02, 0.05, saturate(-dot(dir, normal))).x);
}

// A cor no fim de um raio, já com a água que ele atravessa no caminho. far: até onde ele foi; pixel: metros por ponto da
// tela naquela distância.
float3 wetted(Frame* frame, float3 from, float3 dir, float far, float pixel, float3 seen) {
    float nearest = far, meters = 0;
    if (frame.bend > 0) {
        // Perto do ponto, o mundo redondo é o plano inclinado.
        dir.y += dot(from.xz - frame.eye.xz, dir.xz) * frame.bend;
        from = frame.unrounded(from);
    }
    int which = -1;
    float3 there = 0;
    for (uint i = 0; i < frame.pondCount; ++i) {
        Pool* pool = frame.ponds + i;
        const float down = -dot(dir, pool.up), high = dot(from - pool.at, pool.up);
        if (down < 1e-3 || high <= 0) continue;
        const float t = high / down;
        if (t >= nearest) continue;
        const float3 p = from + dir * t - pool.at;
        const float2 inside = float2(dot(p, pool.right), dot(p, pool.forward));
        if (any(abs(inside) > float2(pool.half.x, pool.half.z))) continue;
        nearest = t;
        which = int(i);
        there = float3(inside.x, 0, inside.y);
    }
    if (frame.sea != 0 && dir.y < -1e-3 && from.y > frame.water.at.y) {
        const float t = (from.y - frame.water.at.y) / -dir.y;
        if (t < nearest) {
            Water* water = frame.water;
            meters = min(far - t, water.seabed / max(-dir.y, 0.1));
            const float3 color = lerp(water.shallow, water.deep, 1 - exp(-pow(meters / (water.clarity * 2.7), 1.6)));
            return crossed(frame, seen, dir, float3(0, 1, 0), color, clearance(water, meters), 1 - exp(-meters / (water.clarity * 1.6)));
        }
    }
    if (which < 0) return seen;
    Pool* pool = frame.ponds + which;
    const float2 slope = waveAt(pool, there.xz, pixel).yz;
    const float3 normal = normalize(pool.up - pool.right * slope.x - pool.forward * slope.y);
    meters = min(far - nearest, pool.half.y * 2 / max(-dot(dir, pool.up), 0.3));
    return crossed(frame, seen, dir, dot(normal, dir) < 0 ? normal : pool.up, pool.color, lets(pool, meters), 1 - exp(-meters / pool.clear));
}

#endif
