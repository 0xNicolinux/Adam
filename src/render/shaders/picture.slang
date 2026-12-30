// A leitura das imagens dos objetos: pontos nítidos de perto e, de longe, a média do que não cabe na tela.
#ifndef PICTURE
#define PICTURE
#include "render/shaders/scene.slang"

// repeats: a imagem se repete fora de 0 a 1.
float4 picture(uint image, float2 uv, bool hard, bool repeats) {
    const float2 size = sizeOf(image);
    const float2 at = uv * size;
    const float2 dx = ddx(at), dy = ddy(at);
    if (hard && max(length(dx), length(dy)) <= 1.01) return textures[NonUniformResourceIndex(image)].SampleLevel(crisp, repeats ? frac(uv) : uv, 0);
    // De perto, só a divisa entre dois pontos da imagem se mistura, na largura de um ponto da tela.
    const float2 wide = clamp(abs(dx) + abs(dy), 1e-4, 1);
    const float2 seam = floor(at + 0.5);
    const float2 sharp = seam + clamp((at - seam) / wide, -0.5, 0.5);
    // O antisserrilhado soma vários quadros: ler um pouco mais fino que o normal não chia.
    const float2 finer = 0.7 / size;
    if (repeats) return textures[NonUniformResourceIndex(image)].SampleGrad(tiled, sharp / size, dx * finer, dy * finer);
    return textures[NonUniformResourceIndex(image)].SampleGrad(smooth, sharp / size, dx * finer, dy * finer);
}

#endif
