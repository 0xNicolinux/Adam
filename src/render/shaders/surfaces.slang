// Tudo o que é opaco: malhas e sprites, com a mesma luz e a mesma sombra.
#include "render/shaders/around.slang"
#include "render/shaders/custom.slang"
#include "render/shaders/decals.slang"
#include "render/shaders/ground.slang"
#include "render/shaders/light.slang"
#include "render/shaders/mirror.slang"
#include "render/shaders/mist.slang"
#include "render/shaders/picture.slang"
#include "render/shaders/ponds.slang"
#include "render/shaders/sea.slang"
#include "render/shaders/veil.slang"

struct Push {
    Frame* frame;
    Instance* instances;
    Vertex* vertices;
    uint* order;  // que objeto é cada um dos desenhados
    Bone* bones;
    Hold* holds;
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
#ifdef GAME_SURFACE
    float3 local;
#endif
};

[shader("vertex")]
Varying surfaceVertex(uint vertex : SV_VulkanVertexID, uint instance : SV_VulkanInstanceID) {
    const Vertex v = push.vertices[vertex];
    const uint which = push.order[instance];
    const Instance i = push.instances[which];
    const Bone bone = boneAt(push.bones, push.holds, i.bones, vertex);
    const Bone before = boneAt(push.bones, push.holds, i.pastBones, vertex);
    float3 at = i.place(bent(bone, v.at, 1)), then = i.placeBefore(bent(before, v.at, 1));
    float3 normal = i.turn(bent(bone, v.normal, 0));
    const float2 uv = float2(v.u, v.v);
#ifdef GAME_BEND
    float3 pastNormal = normal;
    game::bend(then, pastNormal, spotOf(i, then, v.at, normalize(normal), uv, push.frame.past.time, push.frame.noise));
    game::bend(at, normal, spotOf(i, at, v.at, normalize(normal), uv, push.frame.time, push.frame.noise));
#endif
    at = push.frame.rounded(at);
    then = push.frame.past.rounded(then);
    Varying out;
    out.position = push.frame.onScreen(at);
    out.at = at;
    out.normal = normal;
    out.uv = uv;
    out.now = push.frame.clip.apply(at);
    out.then = push.frame.past.clip.apply(then);
    out.instance = which;
#ifdef GAME_SURFACE
    out.local = v.at;
#endif
    return out;
}

// O relevo é relativo ao desenho; as derivadas dizem para onde ele aponta na cena.
float3 withRelief(float3 normal, float3 at, float2 uv, uint relief, bool hard, bool repeats) {
    const float3 bump = bumpOf(picture(relief, uv, hard, repeats).xy);
    const float3 ax = ddx(at), ay = ddy(at);
    const float2 ux = ddx(uv), uy = ddy(uv);
    const float area = ux.x * uy.y - ux.y * uy.x;
    if (abs(area) < 1e-12) return normal;
    const float3 right = direction((ax * uy.y - ay * ux.y) * sign(area), 0);
    const float3 up = direction((ax * uy.x - ay * ux.x) * sign(area), 0);  // v cresce para baixo
    return direction(right * bump.x + up * bump.y + normal * bump.z, normal);
}

// Um canto claro devolve parte da luz que recebe: escurece menos que um escuro.
float3 bounced(float open, float3 albedo) {
    const float3 a = 2.0404 * albedo - 0.3324, b = -4.7951 * albedo + 0.6417, c = 2.7552 * albedo + 0.6903;
    return max(open, ((open * a + b) * open + c) * open);
}

// O sol em uma superfície que deixa a luz entrar: a beirada da sombra é larga e avermelhada.
float3 seeping(float facing, float soft) {
    const float3 wide = float3(0.28, 0.10, 0.06) * soft;
    return saturate((facing + wide) / (1 + wide));
}

// A superfície de um ponto: a cor da imagem dele e para onde o relevo aponta.
Surface surfaceAt(Varying in, bool front, float3 texel) {
    const Instance i = push.instances[in.instance];
    const bool hard = push.frame.hard != 0;
    float3 normal = direction(in.normal, float3(0, 1, 0)) * (front ? 1 : -1);
    if (i.relief != 0) normal = withRelief(normal, in.at, in.uv, i.relief, hard, i.repeats());
    float gloss = i.gloss, metal = i.metal;
    if (i.finish != 0 && (gloss < 1 || metal > 0)) {
        const float2 finish = picture(i.finish, in.uv, hard, i.repeats()).yz;
        gloss = 1 - (1 - gloss) * finish.x;
        metal *= finish.y;
    }
    return { toLight(texel) * i.tint.rgb, normal, gloss, metal };
}

// O que o shader do jogo muda em um ponto.
void changed(Varying in, bool front, inout Surface own, inout float cover, bool veiled = false) {
#ifdef GAME_SURFACE
    const Instance i = push.instances[in.instance];
    const float3 flat = direction(in.normal, float3(0, 1, 0)) * (front ? 1 : -1);
    Paint paint = { own.albedo, own.normal, own.gloss, own.metal, 0, cover };
    Spot spot = spotOf(i, push.frame.unrounded(in.at), in.local, flat, in.uv, push.frame.time, push.frame.noise);
    if (i.extra != 0) spot.extra = picture(i.extra, in.uv, push.frame.hard != 0, i.repeats());
    if (veiled) {
        Frame* frame = push.frame;
        const float solid = sceneAhead(frame, in.position.xy), here = frame.ahead(in.position.z);
        spot.eye = frame.eye.w > 0 ? frame.eye.xyz : in.at - frame.forward.xyz * here;
        spot.behind = solid < 1e8 ? solid * (length(in.at - spot.eye) / max(here, 1e-4)) : 1e9;
        spot.sunFrom = frame.sunFrom.xyz;
        spot.sunLight = frame.sunLight.xyz;
    }
    game::surface(paint, spot);
    own = { max(paint.color, 0), direction(paint.normal, flat), saturate(paint.gloss), saturate(paint.metal), max(paint.glow, 0) };
    cover = paint.cover;
#endif
}

// Antes da luz: quem está na frente, e para onde aponta.
[shader("fragment")]
float2 depthFragment(Varying in, bool front : SV_IsFrontFace) : SV_Target {
    const Instance i = push.instances[in.instance];
    const float4 texel = picture(i.image, in.uv, push.frame.hard != 0, i.repeats());
    float cover = texel.a;
#ifdef GAME_SURFACE
    Surface own = surfaceAt(in, front, texel.rgb);
    changed(in, front, own, cover);
#endif
    if (cover < cutout) discard;
    return folded(direction(in.normal, float3(0, 1, 0)) * (front ? 1 : -1));
}

// A cor que volta de frente de uma superfície polida: branca e fraca, ou a própria, se é metal.
float3 straight(Surface own) { return lerp(0.04, saturate(own.albedo), own.metal); }
bool polished(Surface own) { return own.gloss > 0 || own.metal > 0; }
float roughOf(Surface own) { return max(1 - own.gloss, 0.05); }

// A cor que sai de um ponto, sem o que ele reflete da cena. near é a luz que rebate até ele; open é quanto da luz do ambiente e do sol rasante chega a ele.
float3 shaded(Varying in, bool front, Surface own, float2 open, float3 near) {
    const Instance i = push.instances[in.instance];
    const Frame frame = *push.frame;
    const float3 flat = direction(in.normal, float3(0, 1, 0)) * (front ? 1 : -1);
    const float3 normal = own.normal;
    const float3 albedo = own.albedo;
    float3 around = ambient(push.frame, normal);
    if (frame.bounced != 0) around = lerp(around, near, frame.bounce);
    float3 light = bounced(open.x, saturate(albedo)) * around;
    const float sun = dot(normal, frame.sunFrom.xyz);
    const float3 lit = i.soft > 0 ? seeping(sun, i.soft) : saturate(sun);
    float seen = 0;
    // O que é macio lê a sombra um pouco para fora: a beirada fica no próprio escuro.
    if (lit.r > 0) seen = open.y * sunlight(push.frame, in.at + normal * (0.02 * i.soft), flat);
    light += frame.sunLight.xyz * lit * seen;
    if (frame.sea != 0) light *= throughWater(push.frame, in.at);
    if (frame.pondCount > 0) light += fromPonds(push.frame, frame.bounce > 0 ? frame.grid.atlas : 0, in.at, flat);
    const float3 toEye = frame.eye.w > 0 ? normalize(frame.eye.xyz - in.at) : -normalize(frame.forward.xyz);
    Shine shine = { toEye, polished(own) ? roughOf(own) : 0, straight(own), 0 };
    light += fromLamps(push.frame, in.now, in.at, normal, 0, shine);
    if (frame.shapes != 0) return light * 0.5;
    if (shine.rough > 0) shine.sum += frame.sunLight.xyz * (seen * glint(shine, normal, frame.sunFrom.xyz));
    return throughAir(push.frame, albedo * (light * (1 - own.metal) + i.tint.w) + own.glow + shine.sum, in.at);
}

// O que a passada dos reflexos precisa saber de cada ponto.
struct Coated {
    Painted seen;
    float2 normal : SV_Target2;
    float4 coat : SV_Target3;
};

[shader("fragment")]
[earlydepthstencil]
Coated surfaceFragment(Varying in, bool front : SV_IsFrontFace) {
    const Instance i = push.instances[in.instance];
    const uint occlusion = push.frame.occlusion;
    const uint ground = i.kind >> 8;
    Surface own;
    if (ground != 0) {
        const float3 at = push.frame.unrounded(in.at);
        const float height = at.y - i.rows[1].w;
        own = groundAt(push.frame.grounds + (ground - 1), push.frame.noise, at, direction(in.normal, float3(0, 1, 0)), height, in.uv, in.now.w);
        own.albedo *= i.tint.rgb;
    } else {
        const float4 texel = picture(i.image, in.uv, push.frame.hard != 0, i.repeats());
        // Outro sprite no mesmo plano tem a mesma profundidade: o vazio deste não pode cobri-lo.
        if (texel.a < cutout) discard;
        own = surfaceAt(in, front, texel.rgb);
    }
    float cover = 1;
    changed(in, front, own, cover);
    if ((i.kind & 4) != 0) own = withDecals(push.frame, own, in.at, direction(in.normal, float3(0, 1, 0)) * (front ? 1 : -1), in.now);
    const float2 open = textures[occlusion].SampleLevel(crisp, in.position.xy / sizeOf(occlusion), 0).xy;
    const float3 near = textures[push.frame.bounced].Load(int3(int2(in.position.xy), 0)).rgb;
    // Sem blocos em volta, a oclusão diz quanto do céu se reflete.
    const float clear = push.frame.bounced != 0 ? 1 : open.x;
    const float4 coat = polished(own) ? float4(sqrt(straight(own) * clear), max(own.gloss, 0.004)) : 0;
    return { { float4(shaded(in, front, own, open, near), 0), moved(in.now, in.then) }, folded(own.normal), coat };
}

// O que deixa ver através dele: a mesma luz, misturada ao que já está atrás.
[shader("fragment")]
Veiled veilFragment(Varying in, bool front : SV_IsFrontFace) {
    const Instance i = push.instances[in.instance];
    const float4 texel = picture(i.image, in.uv, push.frame.hard != 0, i.repeats());
    float cover = ((i.kind & 1) != 0 ? texel.a : step(cutout, texel.a)) * i.opacity;
    Surface own = surfaceAt(in, front, texel.rgb);
    changed(in, front, own, cover, true);
    float3 color = shaded(in, front, own, 1, 0);
    // De um sólido, só o lado de fora: o de dentro apareceria por cima ou por baixo ao acaso.
    if (cover <= 0 || (!front && (i.kind & 2) == 0)) discard;
    if (push.frame.ahead(in.position.z) > sceneAhead(push.frame, in.position.xy)) discard;
    const float ahead = push.frame.ahead(in.position.z);
    if (!polished(own)) return veiledAt(float4(throughMist(push.frame, color * cover, cover, in.position.xy, ahead), cover), ahead);
    // O vidro reflete tanto quanto se fosse opaco: o reflexo não perde força com a transparência.
    Frame* frame = push.frame;
    const float3 toEye = frame.eye.w > 0 ? normalize(frame.eye.xyz - in.at) : -normalize(frame.forward.xyz);
    const float rough = 1 - own.gloss;
    const float3 back = returned(straight(own), rough, saturate(dot(own.normal, toEye)));
    const float3 seen = seenAround(frame, frame.depth, 0, in.at, own.normal, reflect(-toEye, own.normal), rough, 0.5);
    const float shown = (i.kind & 1) != 0 ? texel.a : 1;
    const float3 whole = color * cover + throughAir(frame, seen * back, in.at) * shown;
    return veiledAt(float4(throughMist(frame, whole, cover, in.position.xy, ahead), cover), ahead);
}
