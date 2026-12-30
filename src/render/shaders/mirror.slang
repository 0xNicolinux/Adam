// O que uma superfície polida reflete, sem contar o que a tela mostra: os blocos em volta e o céu.
#ifndef MIRROR
#define MIRROR
#include "render/shaders/grid.slang"
#include "render/shaders/sky.slang"

// rough vai de 0, um espelho, a 1, fosco. normal é a da superfície.
float3 seenToward(Frame* frame, uint atlas, float3 at, float3 normal, float3 dir, float rough, float noise) {
    float4 cone = float4(0, 0, 0, 1);
    if (atlas != 0) cone = alongCone(frame, atlas, at + normal * (frame.grid.cells[0] * 0.1), normal, dir, lerp(0.06, 0.7, rough), noise);
    if (cone.a <= 0) return cone.rgb;
    const float wide = smoothstep(0.15, 0.6, rough);
    if (frame.around.x != 0 && rough > 0.12) return cone.rgb + skyAround(frame, dir, rough * rough * 0.35) * cone.a;
    float3 sky = openLight(frame, dir);
    // Um fosco vê o céu inteiro de uma vez; um espelho vê até as nuvens.
    if (wide < 1) sky = lerp(skyColor(frame, dir, false), sky, wide);
    return cone.rgb + sky * cone.a;
}

// Que parte do que chega volta para a câmera, de cada cor. straight é a de frente; toEye é o cosseno do ângulo.
// Conta aproximada de Karis (2014).
float3 returned(float3 straight, float rough, float toEye) {
    const float4 r = rough * float4(-1, -0.0275, -0.572, 0.022) + float4(1, 0.0425, 1.04, -0.04);
    const float edge = min(r.x * r.x, exp2(-9.28 * toEye)) * r.x + r.y;
    return straight * (-1.04 * edge + r.z) + (1.04 * edge + r.w);
}

#endif
