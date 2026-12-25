// A leitura das imagens dos objetos: pontos nítidos de perto e, de longe, a média do que não cabe na tela.
#ifndef PICTURE
#define PICTURE
#include "render/shaders/scene.slang"

float4 picture(uint image, float2 uv) {
    const float2 size = sizeOf(NonUniformResourceIndex(image));
    const float2 at = uv * size;
    const float2 dx = ddx(at), dy = ddy(at);
    // De perto, só a divisa entre dois pontos da imagem se mistura, na largura de um ponto da tela.
    const float2 wide = clamp(abs(dx) + abs(dy), 1e-4, 1);
    const float2 seam = floor(at + 0.5);
    const float2 sharp = seam + clamp((at - seam) / wide, -0.5, 0.5);
    // O antisserrilhado soma vários quadros: ler um pouco mais fino que o normal não chia.
    const float2 finer = 0.7 / size;
    return textures[NonUniformResourceIndex(image)].SampleGrad(smooth, sharp / size, dx * finer, dy * finer);
}

#endif
