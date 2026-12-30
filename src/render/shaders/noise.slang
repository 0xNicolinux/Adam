// Ruído feito de contas, sem textura. Sai igual em qualquer placa.
#ifndef NOISE
#define NOISE
#include "render/shaders/table.slang"

uint mixed(uint3 p) {
    p = p * 1664525u + 1013904223u;
    p.x += p.y * p.z; p.y += p.z * p.x; p.z += p.x * p.y;
    p ^= p >> 16;
    p.x += p.y * p.z; p.y += p.z * p.x; p.z += p.x * p.y;
    return p.x ^ (p.z >> 7);
}

// De 0 a 1, um número por casa.
float dice(int3 cell) {
    return float(mixed(uint3(cell)) >> 8) / 16777216.0;
}
float2 dice2(int3 cell) {
    const uint h = mixed(uint3(cell));
    return float2(h & 0xffff, h >> 16) / 65536.0;
}

// Ruído suave de 0 a 1 em x, com a inclinação em yzw.
float4 bumps(float3 p) {
    const float3 base = floor(p);
    const int3 c = int3(base);
    const float3 f = p - base;
    const float3 w = f * f * f * (f * (f * 6 - 15) + 10);
    const float3 d = 30 * f * f * (f * (f - 2) + 1);
    const float a = dice(c), b = dice(c + int3(1, 0, 0));
    const float e = dice(c + int3(0, 1, 0)), g = dice(c + int3(1, 1, 0));
    const float h = dice(c + int3(0, 0, 1)), i = dice(c + int3(1, 0, 1));
    const float j = dice(c + int3(0, 1, 1)), k = dice(c + int3(1, 1, 1));
    const float k1 = b - a, k2 = e - a, k3 = h - a;
    const float k4 = a - b - e + g, k5 = a - e - h + j, k6 = a - b - h + i;
    const float k7 = -a + b + e - g + h - i - j + k;
    const float value = a + k1 * w.x + k2 * w.y + k3 * w.z + k4 * w.x * w.y + k5 * w.y * w.z +
                        k6 * w.z * w.x + k7 * w.x * w.y * w.z;
    return float4(value, d * float3(k1 + k4 * w.y + k6 * w.z + k7 * w.y * w.z,
                                    k2 + k5 * w.z + k4 * w.x + k7 * w.z * w.x,
                                    k3 + k6 * w.x + k5 * w.y + k7 * w.x * w.y));
}

// Os sorteios prontos de render/noise.cpp: a placa mistura quatro casas em uma leitura só.
static const float noiseSide = 256;

// O mesmo ruído suave, de 0 a 1, sem a inclinação. Bem mais barato.
float bump(uint table, float3 p) {
    const float3 base = floor(p);
    const float3 f = p - base;
    const float3 w = f * f * f * (f * (f * 6 - 15) + 10);
    const float2 at = base.xy + base.z * float2(37, 119) + w.xy + 0.5;
    const float2 both = textures[table].SampleLevel(tiled, at / noiseSide, 0).rg;
    return lerp(both.x, both.y, w.z);
}

// Quatro tamanhos de ruído somados, de 0 a 1.
float layers(uint table, float3 p) {
    float sum = 0, size = 0.5;
    for (int i = 0; i < 4; ++i) {
        sum += bump(table, p) * size;
        p = p.yzx * 2.03 + 17.3;
        size *= 0.5;
    }
    return sum / 0.9375;
}

// Distância às duas sementes mais próximas, em casas de tamanho 1. O desenho muda devagar com time.
float2 cells(uint table, float2 p, float time) {
    const float2 base = floor(p);
    float2 near = 8;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const float2 cell = base + float2(x, y);
            const float2 r = textures[table].Load(int3(int2(cell) & 255, 0)).ba;
            const float2 seed = cell + 0.5 + 0.38 * sin(time * (0.6 + r.y) + 6.2832 * r);
            const float d = length(seed - p);
            near = d < near.x ? float2(d, near.x) : float2(near.x, min(near.y, d));
        }
    }
    return near;
}

#endif
