// O que todo shader enxerga: a lista de texturas e os três jeitos de lê-las (gpu/device.cpp).
#ifndef TABLE
#define TABLE
[[vk::binding(0)]] Texture2D textures[];
[[vk::binding(1)]] SamplerState smooth;  // mistura vizinhos e níveis menores da textura
[[vk::binding(2)]] SamplerState crisp;  // pixel art: sem misturar vizinhos
[[vk::binding(3)]] SamplerComparisonState shadow;

float2 sizeOf(uint texture) {
    uint width, height;
    textures[texture].GetDimensions(width, height);
    return float2(width, height);
}

// Matriz guardada por linhas, como em render/matrix.hpp.
struct Matrix {
    float4 rows[4];

    float4 apply(float3 p) {
        const float4 v = float4(p, 1);
        return float4(dot(rows[0], v), dot(rows[1], v), dot(rows[2], v), dot(rows[3], v));
    }
};

#endif
