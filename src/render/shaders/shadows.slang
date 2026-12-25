// A profundidade da cena vista por cada luz.
#include "render/shaders/scene.slang"

struct Push {
    ShadowView* view;
    Instance* instances;
    Vertex* vertices;
};
[[vk::push_constant]] Push push;

struct Varying {
    float4 position : SV_Position;
    float2 uv;
    nointerpolation uint image;
};

[shader("vertex")]
Varying shadowVertex(uint vertex : SV_VulkanVertexID, uint instance : SV_VulkanInstanceID) {
    const Vertex v = push.vertices[vertex];
    const Instance i = push.instances[instance];
    return { push.view.matrix.apply(i.place(v.at)), float2(v.u, v.v), i.image };
}

[shader("fragment")]
void shadowFragment(Varying in) {
    if (textures[NonUniformResourceIndex(in.image)].SampleLevel(crisp, in.uv, 0).a < cutout) discard;
}
