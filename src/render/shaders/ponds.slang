// A luz que a água devolve ao que está em volta: o sol que ela reflete em paredes e tetos, tremido pelas ondas, e a cor
// com que tinge o que está no fundo.
#ifndef PONDS
#define PONDS
#include "render/shaders/grid.slang"
#include "render/shaders/light.slang"
#include "render/shaders/pool.slang"
#include "render/shaders/sea.slang"

// O que sobra da luz que desce até um lugar e sobe de volta.
float3 dyedBelow(Frame* frame, float3 at) {
    float3 left = 1;
    for (uint i = 0; i < frame.pondCount; ++i) {
        Pool* pool = frame.ponds + i;
        const float3 path = frame.unrounded(at) - pool.at;
        const float deep = -dot(path, pool.up);
        if (deep <= 0 || deep > pool.half.y + 0.05 || abs(dot(path, pool.right)) > pool.half.x || abs(dot(path, pool.forward)) > pool.half.z) continue;
        left *= lets(pool, deep * 1.7);
    }
    return left;
}

// Quanto do caminho reto entre dois lugares está livre, pelos blocos.
float openPath(Frame* frame, uint atlas, float3 from, float3 to) {
    if (atlas == 0) return 1;
    const float far = distance(from, to);
    const float3 dir = (to - from) / max(far, 1e-4);
    Grid* grid = frame.grid;
    float left = 1, known;
    float t = grid.cells[0] * 1.5;
    for (uint step = 0; step < 28 && left > 0.05; ++step) {
        uint level = min(step / 9, gridLevels - 1);
        float3 p = 0;
        for (; level < gridLevels; ++level) {
            p = (from + dir * t - grid.corners[level]) / grid.cells[level];
            if (all(p > 1) && all(p < float(gridSide) - 1)) break;
        }
        if (level == gridLevels || t > far - grid.cells[level] * 1.8) break;
        left *= 1 - blockAt(atlas, level, p, dir, (from - grid.corners[level]) / grid.cells[level], false, false, false, known).a;
        t += grid.cells[level] * 0.8;
    }
    return saturate((left - 0.05) / 0.95);
}

// O sol que a água reflete até um ponto fora dela.
float3 fromPonds(Frame* frame, uint atlas, float3 at, float3 normal) {
    float3 sum = 0;
    for (uint i = 0; i < frame.pondCount; ++i) {
        Pool* pool = frame.ponds + i;
        const float steep = dot(frame.sunFrom.xyz, pool.up);
        const float high = dot(frame.unrounded(at) - pool.at, pool.up);
        const float reach = 14;
        if (steep < 0.03 || high < 0.02 || high > reach) continue;
        const float3 dir = pool.up * (2 * steep) - frame.sunFrom.xyz;
        const float facing = -dot(normal, dir);
        if (facing <= 0) continue;
        const float3 source = at - dir * (high / steep);
        const float2 p = float2(dot(source - pool.at, pool.right), dot(source - pool.at, pool.forward));
        // As ondas espalham a luz: a borda do reflexo amolece com a altura.
        const float soft = 0.05 + high * 0.12;
        const float2 inside = smoothstep(-soft, soft, float2(pool.half.x, pool.half.z) - abs(p));
        const float shape = inside.x * inside.y;
        if (shape <= 0) continue;
        const float sun = sunlight(frame, source + pool.up * 0.03, pool.up);
        if (sun <= 0) continue;
        const float open = openPath(frame, atlas, source + pool.up * 0.05, at);
        if (open <= 0) continue;
        const float wavy = saturate(pool.waves * 25);
        const float drawn = caustics(frame.noise, (p - pool.flow * frame.time) * (1.1 / max(sqrt(pool.waveSize), 0.3)) / (1 + high * 0.12), frame.time * 1.3);
        const float lines = max(1 + (drawn - 1) * 3.2, 0.1);
        const float back = 0.02 + 0.98 * pow(1 - steep, 5);
        // As ondas inclinadas devolvem mais do que um espelho deitado.
        sum += frame.sunLight.xyz * (facing * shape * sun * open * max(back, 0.05 * wavy) * lerp(1, lines, wavy) * (1 - high / reach));
    }
    return sum;
}

#endif
