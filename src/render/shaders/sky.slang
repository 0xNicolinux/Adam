// O céu aberto: do horizonte ao alto, o sol e as nuvens.
#ifndef SKY
#define SKY
#include "render/shaders/scene.slang"
#include "render/shaders/noise.slang"

// Cobertura e luz das nuvens em uma direção.
float2 cloudAt(Frame* frame, float3 dir) {
    const float cover = frame.zenith.w;
    if (dir.y <= 0.01 || cover <= 0) return 0;
    const float drift = frame.time * 0.004;
    // Um teto curvo: ao longe as nuvens se achatam, sem virar um risco no horizonte.
    const float2 p = dir.xz / (dir.y + 0.16) * 1.7 + float2(drift, 0);
    const float2 toSun = normalize(frame.sunFrom.xz + 1e-4) * 0.16;
    const float edge = lerp(0.74, 0.34, cover);
    // Forma grande com beirada de flocos pequenos, para a nuvem parecer estofada.
    const float big = layers(float3(p * 0.62, 3.1));
    const float bits = layers(float3(p * 3.1, 7.7));
    const float here = big * 0.8 + bits * 0.2;
    const float sunward = layers(float3((p + toSun) * 0.62, 3.1)) * 0.8 + layers(float3((p + toSun * 0.4) * 3.1, 7.7)) * 0.2;
    const float shape = smoothstep(edge - 0.1, edge + 0.02, here) * smoothstep(0.01, 0.07, dir.y);
    return float2(shape, saturate(0.8 + (here - sunward) * 5 - (here - edge) * 0.9));
}

float3 skyWithoutSun(Frame* frame, float3 dir) {
    if (frame.dome == 0) return frame.backdrop.xyz;
    const float3 clear = lerp(frame.zenith.xyz, frame.backdrop.xyz, exp(-max(dir.y, 0) * 5.5));
    const float2 cloud = cloudAt(frame, dir);
    const float3 white = lerp(frame.skyLight.xyz * 1.15, frame.sunLight.xyz * 0.75 + frame.skyLight.xyz * 0.8, cloud.y);
    const float near = saturate(dot(dir, frame.sunFrom.xyz));
    const float3 glow = frame.sunLight.xyz * (pow(near, 6) * 0.03 + pow(near, 90) * 0.12);
    return lerp(clear, white, cloud.x * 0.92) + glow;
}

// O céu como a água o devolve: as nuvens viram manchas suaves, sem contorno.
float3 skyMirrored(Frame* frame, float3 dir) {
    if (frame.dome == 0) return frame.backdrop.xyz;
    const float3 clear = lerp(frame.zenith.xyz, frame.backdrop.xyz, exp(-max(dir.y, 0) * 5.5));
    return lerp(clear, frame.skyLight.xyz, frame.zenith.w * 0.3);
}

float3 skyColor(Frame* frame, float3 dir) {
    const float3 sky = skyWithoutSun(frame, dir);
    if (frame.dome == 0) return sky;
    const float disc = smoothstep(0.99985, 0.99993, dot(dir, frame.sunFrom.xyz));
    return sky + frame.sunLight.xyz * (disc * 30 * (1 - cloudAt(frame, dir).x));
}

#endif
