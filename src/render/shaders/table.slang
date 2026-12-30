// O que todo shader enxerga: a lista de texturas e os três jeitos de lê-las (gpu/device.cpp).
#ifndef TABLE
#define TABLE
[[vk::binding(0)]] Texture2D textures[];
[[vk::binding(1)]] SamplerState smooth;  // mistura vizinhos e níveis menores da textura
[[vk::binding(2)]] SamplerState crisp;  // pixel art: sem misturar vizinhos
[[vk::binding(3)]] SamplerComparisonState shadow;
[[vk::binding(4)]] SamplerState tiled;  // como smooth, mas a imagem se repete

float2 sizeOf(uint texture) {
    uint width, height;
    // Objetos vizinhos na tela podem ter imagens diferentes, e a marca de quem chama se perde aqui.
    textures[NonUniformResourceIndex(texture)].GetDimensions(width, height);
    return float2(width, height);
}

// Para onde um relevo aponta. As imagens comprimidas só têm dois números, e o terceiro sai deles.
float3 bumpOf(float2 texel) {
    const float2 xy = texel * 2 - 1;
    return float3(xy, sqrt(max(1 - dot(xy, xy), 0.01)));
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
