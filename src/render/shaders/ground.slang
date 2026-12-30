// O chão de um terreno: texturas que se repetem, misturadas pela inclinação, pela altura e pela pintura.
#ifndef GROUND
#define GROUND
#include "render/shaders/noise.slang"
#include "render/shaders/scene.slang"

// O que a luz precisa saber de um ponto.
struct Surface {
    float3 albedo;
    float3 normal;
    float gloss;
    float metal;
    float3 glow;  // luz própria que o shader do jogo soma
};

// De quanto para quanto algo cresce, sem dividir por zero.
float rising(float2 span, float value) { return smoothstep(span.x, span.y, value); }

// Uma textura em um ponto da cena. Num barranco ela vem de lado, para não esticar.
Surface laid(GroundLayer layer, float3 at, float3 normal, float3 dx, float3 dy, float away) {
    float3 sides = pow(abs(normal), 4);
    // O que quase não aparece sai de mansinho: um corte seco deixava um risco na parede.
    sides = max(sides / (sides.x + sides.y + sides.z) - 0.03, 0);
    sides /= sides.x + sides.y + sides.z;
    // De longe, a mesma imagem bem maior por cima: sem isso, a repetição vira uma grade.
    const float broad = smoothstep(12, 70, away) * 0.55;
    Surface sum = { float3(0), normal, layer.gloss, 0 };
    for (uint i = 0; i < 3; ++i) {
        if (sides[i] <= 0) continue;
        const float3 right = i == 0 ? float3(0, 0, 1) : float3(1, 0, 0);
        const float3 up = i == 1 ? float3(0, 0, -1) : float3(0, 1, 0);
        const float2 uv = float2(dot(at, right), -dot(at, up)) * layer.scale;
        const float2 ux = float2(dot(dx, right), -dot(dx, up)) * layer.scale * 0.7;
        const float2 uy = float2(dot(dy, right), -dot(dy, up)) * layer.scale * 0.7;
        Texture2D image = textures[NonUniformResourceIndex(layer.image)];
        float3 color = toLight(image.SampleGrad(tiled, uv, ux, uy).rgb);
        if (broad > 0) color = lerp(color, toLight(image.SampleGrad(tiled, uv.yx * 0.17, ux.yx * 0.17, uy.yx * 0.17).rgb), broad);
        sum.albedo += color * sides[i];
        if (layer.relief == 0) continue;
        const float2 bump = textures[NonUniformResourceIndex(layer.relief)].SampleGrad(tiled, uv, ux, uy).xy * 2 - 1;
        sum.normal += (right * bump.x + up * bump.y) * sides[i];
    }
    return sum;
}

// Quanto a divisa entre duas texturas avança ou recua em um ponto, perto de -1 a 1. A pintura tem um ponto a cada
// um ou dois metros, e sem isto a borda dela sai lisa como a de um carimbo.
float ragged(uint noise, float3 at, float away) {
    const float fine = saturate(1.5 - away / 120);
    // Inclinado em relação à cena: com as casas do ruído alinhadas a uma parede reta, a borda saía em quadradinhos.
    at = float3(dot(at, float3(0.36, 0.48, -0.80)), dot(at, float3(-0.80, 0.60, 0)), dot(at, float3(0.48, 0.64, 0.60)));
    return (bump(noise, at * 0.31) - 0.5) * 1.1 + (bump(noise, at * 1.13 + 40) - 0.5) * 0.8 +
           (bump(noise, at * 4.7 + 90) - 0.5) * 0.6 * fine;
}

// noise: a tabela de sorteios. height é a altura no terreno, em metros; uv, o lugar na imagem inteira dele.
// dx e dy: quanto ele anda de um ponto da tela ao vizinho.
Surface groundAt(Ground* ground, uint noise, float3 at, float3 normal, float height, float2 uv, float away, float3 dx,
                 float3 dy) {
    // Em uma caverna, uv.x é 2 na boca e 3 no fundo: ali, o que cobre os barrancos cobre também o piso.
    const bool under = uv.x > 1.5;
    const float tilt = lerp(degrees(acos(clamp(normal.y, -1, 1))), 90, under ? saturate(uv.x - 2) : 0);
    float paint[6];
    for (uint i = 0; i < 2; ++i) {
        const float3 one = ground.paints[i] != 0 ? textures[NonUniformResourceIndex(ground.paints[i])].SampleLevel(smooth, uv, 0).rgb : 0;
        for (uint c = 0; c < 3; ++c) paint[i * 3 + c] = one[c];
    }
    // De cima para baixo: o que uma textura cobre por inteiro nem é lido.
    Surface sum = { float3(0), float3(0), 0, 0 };
    float left = 1;
    float torn = 0;
    bool known = false;
    for (int i = int(ground.count) - 1; i >= 0 && left > 0.004; --i) {
        const GroundLayer layer = ground.layers[i];
        float share = rising(layer.slope, tilt) * rising(layer.above, height);
        if (layer.paint != 0) share *= under ? 0 : paint[layer.paint - 1];
        if (i == 0) share = 1;
        if (share <= 0) continue;
        const Surface one = laid(layer, at, normal, dx, dy, away);
        // Na divisa, as partes claras de uma aparecem antes: a passagem fica irregular, como no chão de verdade.
        const float light = dot(one.albedo, float3(0.3, 0.6, 0.1));
        const float between = share * (1 - share);
        if (between > 0.01 && !known) {
            torn = ragged(noise, at, away);
            known = true;
        }
        const float cover = i == 0 ? 1 : smoothstep(0.3, 0.7, share + ((light - 0.2) * 4 + torn * 3) * between);
        sum.albedo += one.albedo * (cover * left);
        sum.normal += one.normal * (cover * left);
        sum.gloss += one.gloss * (cover * left);
        left *= 1 - cover;
    }
    sum.normal = normalize(sum.normal);
    return sum;
}
Surface groundAt(Ground* ground, uint noise, float3 at, float3 normal, float height, float2 uv, float away) {
    return groundAt(ground, noise, at, normal, height, uv, away, ddx(at), ddy(at));
}

#endif
