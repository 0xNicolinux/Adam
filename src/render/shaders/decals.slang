// As marcas: imagens projetadas no que já está na cena, como sangue, rachadura, poça ou pegada.
#ifndef DECALS
#define DECALS
#include "render/shaders/ground.slang"
#include "render/shaders/light.slang"

float4 markAt(uint image, float2 uv, float2 dx, float2 dy, bool hard) {
    if (hard) return textures[NonUniformResourceIndex(image)].SampleLevel(crisp, uv, 0);
    return textures[NonUniformResourceIndex(image)].SampleGrad(smooth, uv, dx * 0.7, dy * 0.7);
}

// Troca a cor, o relevo e o acabamento de uma superfície pelos das marcas que passam por ela, na ordem.
// flat é para onde ela aponta sem o relevo; now, ela na tela.
Surface withDecals(Frame* frame, Surface own, float3 at, float3 flat, float4 now) {
    const uint words = (frame.decalCount + 31) / 32;
    if (words == 0) return own;
    const float3 ax = ddx(at), ay = ddy(at);
    const uint first = clusterOf(frame, now) * words;
    for (uint w = 0; w < words; ++w) {
        for (uint left = frame.decalClusters[first + w]; left != 0; left &= left - 1) {
            const Decal d = frame.decals[w * 32 + firstbitlow(left)];
            const float3 path = at - d.at;
            const float3 p = float3(dot(path, d.right), dot(path, d.up), dot(path, d.forward));
            if (any(abs(p) >= 1)) continue;
            // De lado a imagem esticaria: a marca só pega no que está mais ou menos de frente para ela. A passagem é
            // curta: em uma face reta ela seria uma mancha desbotada.
            const float facing = dot(flat, normalize(d.forward));
            float cover = d.show * smoothstep(0.32, 0.42, facing) * saturate((1 - abs(p.z)) * 5);
            if (cover <= 0) continue;
            const float2 uv = float2(p.x, -p.y) * 0.5 + 0.5;
            const float2 dx = float2(dot(ax, d.right), -dot(ax, d.up)) * 0.5, dy = float2(dot(ay, d.right), -dot(ay, d.up)) * 0.5;
            float4 texel = 1;
            if (d.image != 0) texel = markAt(d.image, uv, dx, dy, frame.hard != 0);
            // Sem imagem, uma mancha redonda de beirada macia.
            else texel.a = smoothstep(1, 0.4, length(p.xy));
            cover *= texel.a;
            if (cover <= 0) continue;
            own.albedo = lerp(own.albedo, toLight(texel.rgb) * d.tint, cover);
            if (d.gloss >= 0) own.gloss = lerp(own.gloss, d.gloss, cover);
            if (d.metal >= 0) own.metal = lerp(own.metal, d.metal, cover);
            if (d.relief != 0) {
                const float3 bump = bumpOf(markAt(d.relief, uv, dx, dy, frame.hard != 0).xy);
                const float3 right = normalize(d.right - own.normal * dot(d.right, own.normal));
                const float3 up = normalize(d.up - own.normal * dot(d.up, own.normal));
                own.normal = normalize(lerp(own.normal, right * bump.x + up * bump.y + own.normal * bump.z, cover));
            } else if (d.gloss > 0.5) {
                // O molhado e o polido enchem os buracos: o relevo do chão some debaixo deles.
                own.normal = normalize(lerp(own.normal, flat, cover * d.gloss));
            }
        }
    }
    return own;
}

#endif
