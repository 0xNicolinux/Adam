// O que todo shader enxerga: a lista de texturas e os três jeitos de lê-las (gpu/device.cpp).
[[vk::binding(0)]] Texture2D textures[];
[[vk::binding(1)]] SamplerState smooth;
[[vk::binding(2)]] SamplerState crisp;  // pixel art: sem misturar vizinhos
[[vk::binding(3)]] SamplerComparisonState shadow;

// Matriz guardada por linhas, como em render/matrix.hpp.
struct Matrix {
    float4 rows[4];

    float4 apply(float3 p) {
        const float4 v = float4(p, 1);
        return float4(dot(rows[0], v), dot(rows[1], v), dot(rows[2], v), dot(rows[3], v));
    }
};
