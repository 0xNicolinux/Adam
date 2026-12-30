// A camada de nuvens vista de longe, sem percorrer: o que a água reflete dela e o quanto ela tapa o sol.
#ifndef SHEET
#define SHEET
#include "render/shaders/scene.slang"

// Quanto do céu as nuvens cobrem em um lugar, de 0 a 1. Igual para quem as percorre (clouds.slang).
float coverAt(Frame* frame, uint weather, float2 at) {
    const float2 wide = (at - frame.sheetWind.xz * frame.time) / (900 * frame.sheetTint.w);
    const float cover = textures[weather].SampleLevel(tiled, wide, 0).r * 0.6 + textures[weather].SampleLevel(tiled, wide * 2.7 + 0.31, 0).g * 0.4;
    return saturate((cover - (1 - frame.sheet.z)) / 0.32);
}

// Quanto do que há atrás da camada ela esconde de quem olha de at para dir.
float sheetAlong(Frame* frame, uint weather, float3 at, float3 dir) {
    if (weather == 0 || frame.sheet.w <= 0) return 0;
    const float tall = frame.sheet.y - frame.sheet.x, middle = frame.sheet.x + tall * 0.35;
    const float high = frame.unrounded(at).y;
    // Perto do horizonte dela o ar já cobre tudo.
    const float rise = dir.y + dot(at.xz - frame.eye.xz, dir.xz) * frame.bend;
    if (high >= middle || rise < 0.02) return 0;
    const float far = crossing(high - middle, rise, dot(dir.xz, dir.xz) * frame.bend * 0.5);
    const float cover = coverAt(frame, weather, at.xz + dir.xz * far);
    return (1 - exp(-cover * cover * frame.sheet.w * tall * 0.6 / max(rise, 0.25))) * smoothstep(4200, 2900, far);
}

// A cor média dela por baixo.
float3 sheetColor(Frame* frame) {
    return (ambient(frame, float3(0, 0.1, 0)) * 0.55 + frame.sunLight.xyz * 0.16) * frame.sheetTint.xyz;
}

#endif
