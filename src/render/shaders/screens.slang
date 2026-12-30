// O acabamento que o jogo escreveu, por cima da imagem pronta e por baixo da interface.
#include "render/shaders/custom.slang"

#ifndef GAME_SCREEN
namespace game {
float3 screen(View view) { return view.color(view.uv); }
}
#endif

struct Push {
    Frame* frame;
    uint image;
    uint depth;
    float3 dials;
    float3 dialTint;
};
[[vk::push_constant]] Push push;

struct Varying {
    float4 position : SV_Position;
    float2 uv;
};

[shader("vertex")]
Varying screenVertex(uint vertex : SV_VulkanVertexID) {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return { float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1), uv };
}

[shader("fragment")]
float4 screenFragment(Varying in) : SV_Target {
    const View view = { in.uv, sizeOf(push.image), push.frame.time, push.dials, push.dialTint, push.image, push.depth, push.frame.noise, push.frame };
    return float4(saturate(game::screen(view)), 1);
}
