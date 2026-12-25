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
float4 domeFragment(Varying in) : SV_Target {
    return float4(skyColor(push.frame, normalize(push.frame.ray(in.screen))), 1);
}
