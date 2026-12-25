// Tudo o que é opaco: malhas e sprites, com a mesma luz e a mesma sombra.
#include "render/shaders/scene.slang"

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
    nointerpolation uint instance;
};

[shader("vertex")]
Varying surfaceVertex(uint vertex : SV_VulkanVertexID, uint instance : SV_VulkanInstanceID) {
    const Vertex v = push.vertices[vertex];
    const Instance i = push.instances[instance];
    const float3 at = i.place(v.at);
    return { push.frame.clip.apply(at), at, i.turn(v.normal), float2(v.u, v.v), instance };
}

// Quanto da luz chega: 0 na sombra, 1 fora dela. A borda é a média de 25 leituras.
float lit(ShadowView view, float3 at, float3 normal) {
    const float w = view.matrix.apply(at).w;
    // Afasta o ponto da superfície, para ela não fazer sombra em si mesma. A leitura mais distante das 25
    // está a 4,2 pontos, na diagonal.
    const float4 clip = view.matrix.apply(at + normal * (view.texel.x * w * 4.5));
    if (clip.w <= 0) return 1;
    const float3 p = clip.xyz / clip.w;
    if (any(abs(p.xy) > 1) || p.z <= 0 || p.z >= 1) return 1;
    uint width, height;
    textures[push.frame.atlas].GetDimensions(width, height);
    const float2 step = 1.0 / float2(width, height);
    const float2 low = view.tile.xy + step * 0.5;
    const float2 high = view.tile.xy + view.tile.zw - step * 0.5;
    const float2 center = view.tile.xy + float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5) * view.tile.zw;
    float sum = 0;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            const float2 uv = clamp(center + float2(x, y) * step, low, high);
            sum += textures[push.frame.atlas].SampleCmpLevelZero(shadow, uv, p.z);
        }
    }
    return sum / 25;
}

uint faceOf(float3 d) {
    const float3 a = abs(d);
    if (a.x >= a.y && a.x >= a.z) return d.x > 0 ? 0 : 1;
    if (a.y >= a.z) return d.y > 0 ? 2 : 3;
    return d.z > 0 ? 4 : 5;
}

float3 fromLamp(Lamp lamp, float3 at, float3 normal) {
    const float3 path = lamp.at - at;
    const float far = length(path);
    const float facing = dot(normal, path / max(far, 1e-4));
    if (far >= lamp.reach || facing <= 0) return 0;
    // Cai com o quadrado da distância e chega a zero no alcance, sem degrau.
    const float edge = saturate(1 - pow(far / lamp.reach, 4));
    const float fall = edge * edge / (far * far + 0.05);
    const ShadowView view = push.frame.views[lamp.firstView + faceOf(-path)];
    return lamp.light * (facing * fall * lit(view, at, normal));
}

// O relevo é relativo ao desenho; as derivadas dizem para onde ele aponta na cena.
float3 withRelief(float3 normal, float3 at, float2 uv, uint relief) {
    const float3 bump = textures[NonUniformResourceIndex(relief)].SampleLevel(crisp, uv, 0).xyz * 2 - 1;
    const float3 ax = ddx(at), ay = ddy(at);
    const float2 ux = ddx(uv), uy = ddy(uv);
    const float area = ux.x * uy.y - ux.y * uy.x;
    if (abs(area) < 1e-12) return normal;
    const float3 right = normalize((ax * uy.y - ay * ux.y) / area);
    const float3 up = -normalize((ay * ux.x - ax * uy.x) / area);  // v cresce para baixo
    return normalize(right * bump.x + up * bump.y + normal * bump.z);
}

[shader("fragment")]
float4 surfaceFragment(Varying in, bool front : SV_IsFrontFace) : SV_Target {
    const Instance i = push.instances[in.instance];
    const float4 texel = textures[NonUniformResourceIndex(i.image)].SampleLevel(crisp, in.uv, 0);
    const Frame frame = *push.frame;
    float3 normal = normalize(in.normal) * (front ? 1 : -1);
    const float3 flat = normal;
    if (i.relief != 0) normal = withRelief(normal, in.at, in.uv, i.relief);
    // Depois das derivadas, que precisam dos pontos vizinhos.
    if (texel.a < cutout) discard;

    float3 light = lerp(frame.groundLight.xyz, frame.skyLight.xyz, normal.y * 0.5 + 0.5);
    const float sun = dot(normal, frame.sunFrom.xyz);
    if (sun > 0) light += frame.sunLight.xyz * (sun * lit(frame.views[0], in.at, flat));
    for (uint l = 0; l < frame.lampCount; ++l) light += fromLamp(frame.lamps[l], in.at, normal);
    const float3 albedo = toLight(texel.rgb) * i.tint.rgb;
    return float4(albedo * (light + i.tint.w), 1);
}
