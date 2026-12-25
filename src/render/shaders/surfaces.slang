// Tudo o que é opaco: malhas e sprites, com a mesma luz e a mesma sombra.
#include "render/shaders/light.slang"
#include "render/shaders/picture.slang"
#include "render/shaders/sea.slang"

struct Push {
    Frame* frame;
    Instance* instances;
    Vertex* vertices;
};
[[vk::push_constant]] Push push;

struct Varying {
    float4 position : SV_Position;
    float3 at;
    float3 normal;
    float2 uv;
    float4 now;
    float4 then;
    nointerpolation uint instance;
};

[shader("vertex")]
Varying surfaceVertex(uint vertex : SV_VulkanVertexID, uint instance : SV_VulkanInstanceID) {
    const Vertex v = push.vertices[vertex];
    const Instance i = push.instances[instance];
    const float3 at = i.place(v.at);
    return { push.frame.onScreen(at), at, i.turn(v.normal), float2(v.u, v.v), push.frame.clip.apply(at),
             push.frame.past.clip.apply(i.placeBefore(v.at)), instance };
}

// O relevo é relativo ao desenho; as derivadas dizem para onde ele aponta na cena.
float3 withRelief(float3 normal, float3 at, float2 uv, uint relief) {
    const float3 bump = picture(relief, uv).xyz * 2 - 1;
    const float3 ax = ddx(at), ay = ddy(at);
    const float2 ux = ddx(uv), uy = ddy(uv);
    const float area = ux.x * uy.y - ux.y * uy.x;
    if (abs(area) < 1e-12) return normal;
    const float3 right = normalize((ax * uy.y - ay * ux.y) / area);
    const float3 up = -normalize((ay * ux.x - ax * uy.x) / area);  // v cresce para baixo
    return normalize(right * bump.x + up * bump.y + normal * bump.z);
}

[shader("fragment")]
Painted surfaceFragment(Varying in, bool front : SV_IsFrontFace) {
    const Instance i = push.instances[in.instance];
    const float4 texel = picture(i.image, in.uv);
    const Frame frame = *push.frame;
    float3 normal = normalize(in.normal) * (front ? 1 : -1);
    const float3 flat = normal;
    if (i.relief != 0) normal = withRelief(normal, in.at, in.uv, i.relief);
    // Depois das derivadas, que precisam dos pontos vizinhos.
    if (texel.a < cutout) discard;

    float3 light = lerp(frame.groundLight.xyz, frame.skyLight.xyz, normal.y * 0.5 + 0.5);
    const float sun = dot(normal, frame.sunFrom.xyz);
    if (sun > 0) light += frame.sunLight.xyz * (sun * lit(frame.atlas, frame.views[0], in.at, flat));
    if (frame.sea != 0) light *= throughWater(push.frame, in.at);
    for (uint l = 0; l < frame.lampCount; ++l) light += fromLamp(push.frame, frame.lamps[l], in.at, normal);
    const float2 motion = moved(in.now, in.then);
    if (frame.shapes != 0) return { float4(light * 0.5, 0), motion };
    const float3 albedo = toLight(texel.rgb) * i.tint.rgb;
    return { float4(albedo * (light + i.tint.w), 0), motion };
}
