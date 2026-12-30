// O céu aberto: do horizonte ao alto, o sol e as nuvens.
#ifndef SKY
#define SKY
#include "render/shaders/noise.slang"
#include "render/shaders/scene.slang"

// Cobertura e luz das nuvens em uma direção.
float2 cloudAt(Frame* frame, float3 dir) {
    const float cover = frame.zenith.w;
    if (dir.y <= 0.01 || cover <= 0) return 0;
    const float drift = frame.time * 0.004;
    // Um teto curvo: ao longe as nuvens se achatam, sem virar um risco no horizonte.
    // O deslocamento escolhe um trecho com nuvens espalhadas.
    const float2 p = dir.xz / (dir.y + 0.16) * 1.7 + float2(40 + drift, 23);
    const float2 toSun = normalize(frame.sunFrom.xz + 1e-4) * 0.16;
    const float edge = lerp(0.74, 0.34, cover);
    // Forma grande com beirada de flocos pequenos, para a nuvem parecer estofada.
    const float big = layers(frame.noise, float3(p * 0.62, 3.1));
    const float bits = layers(frame.noise, float3(p * 3.1, 7.7));
    const float here = big * 0.8 + bits * 0.2;
    const float sunward = layers(frame.noise, float3((p + toSun) * 0.62, 3.1)) * 0.8 + layers(frame.noise, float3((p + toSun * 0.4) * 3.1, 7.7)) * 0.2;
    const float shape = smoothstep(edge - 0.1, edge + 0.02, here) * smoothstep(0.01, 0.07, dir.y);
    return float2(shape, saturate(0.8 + (here - sunward) * 5 - (here - edge) * 0.9));
}

// A foto do céu em uma direção; blur, em voltas, escolhe a versão menor dela.
float3 skyPhoto(Frame* frame, float3 dir, float blur) {
    dir = frame.fromHorizon(dir);
    const float2 at = float2(atan2(dir.x, -dir.z), acos(clamp(dir.y, -1, 1))) / 6.2831853;
    float3 sum = 0;
    for (uint i = 0; i < 2; ++i) {
        const SkyPhoto photo = frame.photos[i];
        const float share = i == 0 ? 1 : frame.photoMix;
        if (photo.image == 0 || share <= 0) continue;
        Texture2D image = textures[NonUniformResourceIndex(photo.image)];
        uint wide, high;
        image.GetDimensions(wide, high);
        const float level = blur > 0 ? log2(max(blur * wide, 1)) : 0;
        const float half = 0.5 * exp2(ceil(level)) / high;  // a borda de cima não emenda com a de baixo
        const float2 uv = float2(at.x + 0.5 + photo.turn, clamp(at.y * wide / high, half, 1 - half));
        sum = lerp(sum, toLight(image.SampleLevel(tiled, uv, level).rgb), share);
    }
    return sum * frame.photoPower;
}

// O disco do sol. Coberto em parte, ele perde a força e o contorno.
float sunDisc(Frame* frame, float3 dir) {
    const float shown = frame.sunFrom.w;
    return shown <= 0 ? 0 : shown * shown * smoothstep(lerp(0.9985, 0.99985, shown), 0.99993, dot(dir, frame.sunFrom.xyz));
}

// disc: com o disco do sol.
float3 skyColor(Frame* frame, float3 dir, bool disc = true) {
    if (frame.dome == 0) return frame.backdrop.xyz;
    if (frame.photos[0].image != 0) {
        const float round = disc ? sunDisc(frame, dir) : 0;
        return skyPhoto(frame, dir, 0) + frame.sunLight.xyz * (round * 30);
    }
    const float3 lifted = frame.fromHorizon(dir);
    const float3 clear = lerp(frame.zenith.xyz, frame.backdrop.xyz, exp(-max(lifted.y, 0) * 5.5));
    const float2 cloud = cloudAt(frame, lifted);
    const float3 white = lerp(frame.skyLight.xyz * 1.15, frame.sunLight.xyz * 0.75 + frame.skyLight.xyz * 0.8, cloud.y);
    const float near = saturate(dot(dir, frame.sunFrom.xyz));
    const float3 glow = frame.sunLight.xyz * (pow(near, 6) * 0.03 + pow(near, 90) * 0.12);
    const float sun = disc ? sunDisc(frame, dir) : 0;
    return lerp(clear, white, cloud.x * 0.92) + glow + frame.sunLight.xyz * (sun * 30 * (1 - cloud.x));
}

// O céu como a água o devolve: as nuvens viram manchas suaves, sem contorno.
float3 skyMirrored(Frame* frame, float3 dir) {
    if (frame.dome == 0) return frame.backdrop.xyz;
    if (frame.around.x != 0) return skyAround(frame, frame.fromHorizon(dir), 0.012);
    if (frame.photos[0].image != 0) return skyPhoto(frame, dir, 0.01);
    const float3 clear = lerp(frame.zenith.xyz, frame.backdrop.xyz, exp(-max(frame.fromHorizon(dir).y, 0) * 5.5));
    return lerp(clear, frame.skyLight.xyz, frame.zenith.w * 0.3);
}

#endif
