// O céu atrás de tudo: só onde nada foi desenhado.
#include "render/shaders/sky.slang"

struct Push { Frame* frame; };
[[vk::push_constant]] Push push;

struct Varying {
    float4 position : SV_Position;
    float2 screen;
};

[shader("vertex")]
Varying domeVertex(uint vertex : SV_VulkanVertexID) {
    const float2 screen = float2((vertex << 1) & 2, vertex & 2) * 2 - 1;
    return { float4(screen, 0, 1), screen };
}

[shader("fragment")]
Painted domeFragment(Varying in) {
    Frame* frame = push.frame;
    const float3 ray = frame.ray(in.screen);
    // O céu está longe demais para se mover com a câmera: só o giro dela conta.
    const float3 before = frame.past.eye.xyz + ray * 1e4;
    const float2 motion = frame.eye.w > 0 ? moved(frame.clip.apply(frame.eye.xyz + ray * 1e4), frame.past.clip.apply(before)) : 0;
    return { float4(skyColor(frame, normalize(ray)), 0), motion };
}
