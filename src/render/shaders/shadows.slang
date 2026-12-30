// A profundidade da cena vista por cada luz.
#include "render/shaders/custom.slang"
#include "render/shaders/scene.slang"

struct Push {
    ShadowView* view;
    Instance* instances;
    Vertex* vertices;
    uint* order;  // que objeto é cada um dos desenhados
    Bone* bones;
    Hold* holds;
};
[[vk::push_constant]] Push push;

struct Varying {
    float4 position : SV_Position;
    float2 uv;
    nointerpolation uint image;
    nointerpolation float opacity;
    nointerpolation uint kind;
#ifdef GAME_SURFACE
    float3 at;
    float3 local;
    float3 normal;
    nointerpolation uint instance;
#endif
};

[shader("vertex")]
Varying shadowVertex(uint vertex : SV_VulkanVertexID, uint instance : SV_VulkanInstanceID) {
    const Vertex v = push.vertices[vertex];
    const Instance i = push.instances[push.order[instance]];
    const Bone bone = boneAt(push.bones, push.holds, i.bones, vertex);
    float3 at = i.place(bent(bone, v.at, 1));
    const float2 uv = float2(v.u, v.v);
    Varying out;
#if defined(GAME_BEND) || defined(GAME_SURFACE)
    float3 normal = i.turn(bent(bone, v.normal, 0));
#endif
#ifdef GAME_BEND
    game::bend(at, normal, spotOf(i, at, v.at, normalize(normal), uv, push.view.now.x, asuint(push.view.now.y)));
#endif
#ifdef GAME_SURFACE
    out.at = at;
    out.local = v.at;
    out.normal = normal;
    out.instance = push.order[instance];
#endif
    out.position = push.view.matrix.apply(rounded(push.view.curve, at));
    out.uv = uv;
    out.image = i.image;
    out.opacity = i.opacity;
    out.kind = i.kind;
    return out;
}

[shader("fragment")]
void shadowFragment(Varying in) {
    const float4 texel = textures[NonUniformResourceIndex(in.image)].SampleLevel(crisp, (in.kind & repeated) != 0 ? frac(in.uv) : in.uv, 0);
    float cover = texel.a * in.opacity;
#ifdef GAME_SURFACE
    const Instance i = push.instances[in.instance];
    const float3 normal = normalize(in.normal);
    Paint paint = { toLight(texel.rgb) * i.tint.rgb, normal, max(i.gloss, 0), max(i.metal, 0), 0, cover };
    Spot spot = spotOf(i, in.at, in.local, normal, in.uv, push.view.now.x, asuint(push.view.now.y));
    if (i.extra != 0) spot.extra = textures[NonUniformResourceIndex(i.extra)].SampleLevel(smooth, in.uv, 0);
    game::surface(paint, spot);
    cover = paint.cover;
#endif
    // O que é meio transparente deixa passar parte da luz: a sombra tem furos, que a borda macia mistura.
    const bool veiled = in.opacity < 1 || (in.kind & 1) != 0;
    if (cover < (veiled ? pattern(uint2(in.position.xy)) : cutout)) discard;
}
