// O que está em volta de uma superfície polida e a tela não mostra. Com os raios da placa (RAYS), o próprio objeto,
// nítido; sem eles, os blocos.
#ifndef AROUND
#define AROUND
#include "render/shaders/ground.slang"
#include "render/shaders/light.slang"
#include "render/shaders/mirror.slang"
#include "render/shaders/sea.slang"
#include "render/shaders/trace.slang"
#include "render/shaders/wet.slang"

#ifdef RAYS

// Onde um raio bateu.
struct Struck {
    float far;       // metros até lá
    uint part;       // em Frame.rayParts
    uint triangle;
    float2 inside;   // quanto valem o segundo e o terceiro cantos
};

// A cena dos raios é plana, e at e dir são do mundo redondo: um raio reto aqui é curvo lá. Vale a corda entre as pontas do
// trecho, de start a reach.
RayDesc rayFrom(Frame* frame, float3 from, float3 dir, float start, float reach) {
    RayDesc ray;
    ray.Origin = from;
    ray.TMin = 0;
    ray.Direction = dir;
    ray.TMax = reach;
    if (frame.bend > 0) {
        ray.Origin = frame.unrounded(from + dir * start);
        ray.TMax = reach - start;
        ray.Direction = (frame.unrounded(from + dir * reach) - ray.Origin) / ray.TMax;
    }
    return ray;
}
RaytracingAccelerationStructure solidsOf(Frame* frame) {
    return RaytracingAccelerationStructure((uint64_t(frame.solids.y) << 32) | uint64_t(frame.solids.x));
}

// Um lugar vazado deixa o raio seguir; o que é meio transparente o segura na proporção, por sorteio.
bool holds(Frame* frame, uint part, uint triangle, float2 inside, float chance) {
    const RayPart own = frame.rayParts[part];
    Instance* i = frame.instances + own.instance;
    // Fumaça e luz desenhadas por um shader do jogo: o raio não sabe a forma delas, e veria a folha inteira.
    if (own.own != 0 && (i.kind & 1) != 0) return false;
    const Vertex a = own.vertices[own.indices[triangle * 3]], b = own.vertices[own.indices[triangle * 3 + 1]], c = own.vertices[own.indices[triangle * 3 + 2]];
    const float2 uv = float2(a.u, a.v) * (1 - inside.x - inside.y) + float2(b.u, b.v) * inside.x + float2(c.u, c.v) * inside.y;
    Texture2D image = textures[NonUniformResourceIndex(i.image)];
    const float there = i.repeats() ? image.SampleLevel(tiled, uv, 0).a : image.SampleLevel(smooth, uv, 0).a;
    const float cover = (i.kind & 1) != 0 ? there : step(cutout, there);
    return cover * i.opacity > chance;
}

// A primeira coisa no caminho. leaves: o que é vazado conta; cada folha custa a leitura de uma imagem, e uma copa tem centenas.
bool strikes(Frame* frame, float3 from, float3 dir, float reach, float chance, bool leaves, out Struck struck) {
    struck = { reach, 0, 0, float2(0) };
    // Em trechos curtos perto e longos ao longe, a corda nunca passa a mais de alguns metros da curva.
    float start = 0, end = frame.bend > 0 ? min(reach, 350) : reach;
    for (;;) {
        RayQuery<RAY_FLAG_NONE> query;
        query.TraceRayInline(solidsOf(frame), leaves ? RAY_FLAG_NONE : RAY_FLAG_CULL_NON_OPAQUE, 0xff, rayFrom(frame, from, dir, start, end));
        while (query.Proceed()) {
            if (holds(frame, query.CandidateInstanceID(), query.CandidatePrimitiveIndex(), query.CandidateTriangleBarycentrics(), chance)) query.CommitNonOpaqueTriangleHit();
        }
        if (query.CommittedStatus() == COMMITTED_TRIANGLE_HIT) {
            struck = { start + query.CommittedRayT(), query.CommittedInstanceID(), query.CommittedPrimitiveIndex(), query.CommittedTriangleBarycentrics() };
            return true;
        }
        if (end >= reach) return false;
        start = end;
        end = reach;
    }
}
// Há algo no caminho?
bool barredTo(Frame* frame, float3 from, float3 dir, float reach, float chance, bool leaves = true) {
    RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> query;
    query.TraceRayInline(solidsOf(frame), leaves ? RAY_FLAG_NONE : RAY_FLAG_CULL_NON_OPAQUE, 0xff, rayFrom(frame, from, dir, 0, reach));
    while (query.Proceed()) {
        if (holds(frame, query.CandidateInstanceID(), query.CandidatePrimitiveIndex(), query.CandidateTriangleBarycentrics(), chance)) query.CommitNonOpaqueTriangleHit();
    }
    return query.CommittedStatus() == COMMITTED_TRIANGLE_HIT;
}

// Uma imagem do objeto, no tamanho em que o reflexo a mostra. sharp: o nível dela para uma imagem de um ponto só.
float4 imageAt(Instance* i, uint image, float2 uv, float sharp) {
    const float2 size = sizeOf(image);
    const float level = max(sharp + 0.5 * log2(size.x * size.y), 0);
    Texture2D from = textures[NonUniformResourceIndex(image)];
    return i.repeats() ? from.SampleLevel(tiled, uv, level) : from.SampleLevel(smooth, uv, level);
}

// A superfície em que o raio bateu. wide: quantos metros dela cabem em um ponto da tela.
Surface struckSurface(Frame* frame, Struck struck, float3 at, float3 dir, float wide, out float3 flat, out float glow) {
    const RayPart own = frame.rayParts[struck.part];
    Instance* i = frame.instances + own.instance;
    const Vertex a = own.vertices[own.indices[struck.triangle * 3]], b = own.vertices[own.indices[struck.triangle * 3 + 1]], c = own.vertices[own.indices[struck.triangle * 3 + 2]];
    const float3 share = float3(1 - struck.inside.x - struck.inside.y, struck.inside);
    const float2 uv = float2(a.u, a.v) * share.x + float2(b.u, b.v) * share.y + float2(c.u, c.v) * share.z;
    flat = i.turn(a.normal * share.x + b.normal * share.y + c.normal * share.z);
    if (dot(flat, dir) > 0) flat = -flat;
    glow = i.tint.w;
    const uint ground = i.kind >> 8;
    if (ground != 0) {
        float3 side, along;
        sidesOf(flat, side, along);
        Surface surface = groundAt(frame.grounds + (ground - 1), frame.noise, at, flat, at.y - i.rows[1].w, uv, struck.far, side * wide, along * wide);
        surface.albedo *= i.tint.rgb;
        return surface;
    }
    const float3 corner = i.place(a.at), right = i.place(b.at) - corner, up = i.place(c.at) - corner;
    const float2 ur = float2(b.u - a.u, b.v - a.v), uu = float2(c.u - a.u, c.v - a.v);
    const float drawn = ur.x * uu.y - ur.y * uu.x;
    const float slanted = max(-dot(flat, dir), 0.1);
    const float sharp = 0.5 * log2(max(abs(drawn), 1e-12) / max(length(cross(right, up)), 1e-12)) + log2(max(wide, 1e-6) / slanted);
    float3 normal = flat;
    if (i.relief != 0 && abs(drawn) > 1e-12) {
        const float3 bump = bumpOf(imageAt(i, i.relief, uv, sharp).xy);
        const float3 across = direction((right * uu.y - up * ur.y) * sign(drawn), 0), down = direction((up * ur.x - right * uu.x) * sign(drawn), 0);
        normal = direction(across * bump.x - down * bump.y + flat * bump.z, flat);
    }
    float gloss = i.gloss, metal = i.metal;
    if (i.finish != 0 && (gloss < 1 || metal > 0)) {
        const float2 finish = imageAt(i, i.finish, uv, sharp).yz;
        gloss = 1 - (1 - gloss) * finish.x;
        metal *= finish.y;
    }
    return { toLight(imageAt(i, i.image, uv, sharp).rgb) * i.tint.rgb, normal, gloss, metal };
}

// O que o shader do jogo pinta só ele sabe: os blocos têm a cor que ele deu. Devolve o quanto eles a sabem.
float4 blockColor(Frame* frame, uint atlas, float3 at, float3 dir) {
    if (atlas == 0) return 0;
    for (uint level = 0; level < gridLevels; ++level) {
        const float3 p = (at - frame.grid.corners[level]) / frame.grid.cells[level];
        const float3 rim = min(p, float(gridSide) - p);
        if (min(rim.x, min(rim.y, rim.z)) <= 1.5) continue;
        float known;
        const float4 there = blockAt(atlas, level, p, dir, p - dir * 4, false, false, false, known);
        return there.a > 0.05 ? float4(there.rgb / there.a, 1) : 0;
    }
    return 0;
}

// O que a superfície achada também reflete: para onde o raio segue e quanto volta de lá.
struct Onward {
    float3 dir;
    float3 flat;
    float rough;
    float3 share;
};

// A cor do que o raio achou, com a luz de lá e sem o que ele reflete. shown: a cor que a tela já tem dali e, no alfa, o
// quanto ela vale. blurry: quem reflete é meio fosco, e soma os vizinhos.
float3 struckColor(Frame* frame, uint atlas, Struck struck, float3 at, float3 dir, float wide, float2 noise, bool blurry, float4 shown, float worth, out Onward next) {
    next = { dir, float3(0), 1, float3(0) };
    if (frame.rayParts[struck.part].own != 0) {
        const float4 known = shown.a < 1 ? blockColor(frame, atlas, at, dir) : float4(0, 0, 0, 1);
        if (known.a > 0) return lerp(known.rgb, shown.rgb, shown.a);
    }
    float3 flat;
    float glow;
    const Surface own = struckSurface(frame, struck, frame.unrounded(at), dir, wide, flat, glow);
    next = { normalize(reflect(dir, own.normal)), flat, 1 - own.gloss, 0 };
    if (own.gloss > 0 || own.metal > 0) next.share = returned(lerp(0.04, saturate(own.albedo), own.metal), next.rough, saturate(-dot(own.normal, dir)));
    if (shown.a >= 1) return shown.rgb;
    const float3 off = at + flat * (0.004 + 0.0005 * struck.far);
    float3 light = ambient(frame, own.normal);
    if (atlas != 0) {
        // Direções quase fixas: um espelho liso não tem vizinhos com que acalmar um sorteio.
        // O meio fosco tem, e um só, para qualquer lado, basta a cada ponto dele.
        const float2 aim = blurry ? frac(noise * float2(13, 29)) : float2(0.36 + 0.28 * noise.x, 0.05 + 0.1 * noise.y);
        light = lerp(light, gathered(frame, atlas, at, flat, aim, blurry ? 1 : worth < 0.35 ? 2 : 4, false), frame.bounce);
    }
    const float facing = saturate(dot(own.normal, frame.sunFrom.xyz));
    if (facing > 0 && dot(flat, frame.sunFrom.xyz) > 0 && any(frame.sunLight.xyz > 0) && !barredTo(frame, off, frame.sunFrom.xyz, 1000, 0.5, !blurry)) light += frame.sunLight.xyz * facing;
    if (frame.sea != 0 && frame.water.shadow != 0) light *= throughWater(frame, at);
    for (uint l = 0; l < frame.lampCount; ++l) light += fromLamp(frame, frame.lamps[l], at, own.normal, 0);
    return lerp(own.albedo * (light * (1 - own.metal) + glow), shown.rgb, shown.a);
}

// O mesmo ponto na tela, se a câmera também o vê: ali a cor já está pronta, com as marcas e a água. No alfa, a certeza.
float4 onScreenToo(Frame* frame, uint depths, uint light, float3 at) {
    if (light == 0 || depths == 0) return 0;
    const float4 p = frame.onScreen(at);
    if (p.w <= 0) return 0;
    const float2 uv = float2(p.x / p.w * 0.5 + 0.5, 0.5 - p.y / p.w * 0.5);
    const float2 rim = min(uv, 1 - uv);
    if (min(rim.x, rim.y) <= 0) return 0;
    // Uma beirada mistura as duas coisas: os quatro pontos em volta têm de ser desta.
    const float4 there = textures[depths].GatherRed(crisp, uv);
    const float here = frame.ahead(p.z / p.w);
    for (uint i = 0; i < 4; ++i) {
        if (abs(frame.ahead(there[i]) - here) > 0.02 + here * 0.01) return 0;
    }
    return float4(textures[light].SampleLevel(smooth, uv, 0).rgb, smoothstep(0, 0.05, min(rim.x, rim.y)));
}

// O que um raio acha, e o que isso reflete. noise: dois sorteios. Alfa 0 = não achou nada. No mar, SUNK
// diz o que está dentro da água, e não conta. worth: que parte disto chega ao olho; o que quase não chega fica mais
// barato.
float4 alongRay(Frame* frame, uint atlas, uint depths, uint light, float3 at, float3 normal, float3 dir, float rough, float2 noise, float worth = 1) {
    const float away = frame.eye.w > 0 ? distance(at, frame.eye.xyz) : 1;
    const float point = 2 * length(frame.up.xyz) / max(sizeOf(depths).y, 1);
    float3 from = at + normal * (0.003 + 0.0005 * away);
    float3 sum = 0, share = 1;
    float went = away;
    for (uint turn = 0; turn < 2; ++turn) {
        Struck struck;
        // Só o que espelha nítido mostra o recorte de uma folha.
        if (!strikes(frame, from, dir, 2000, frame.hard != 0 ? 0.5 : noise.x, frame.hard != 0 || rough < 0.12, struck)) {
            if (turn == 0) return 0;
            return float4(sum + share * wetted(frame, from, dir, 2000, point * went, skyColor(frame, dir, false)), 1);
        }
        const float3 hit = from + dir * struck.far;
        went += struck.far;
#ifdef SUNK
        if (SUNK(hit)) return 0;
#endif
        const float wide = point * (frame.eye.w > 0 ? went : 1) + struck.far * rough * rough * 0.5;
        const float4 shown = onScreenToo(frame, depths, light, hit);
        Onward next;
        float3 seen = struckColor(frame, atlas, struck, hit, dir, wide, noise, frame.hard == 0 && rough > 0.25, shown, worth, next);
#ifndef SUNK
        seen = wetted(frame, from, dir, struck.far, wide, seen);
#endif
        const float clear = 1 - frame.veil(hit);
        sum += share * lerp(airToward(frame, dir), seen, clear);
        share *= next.share * clear;
        if (max(share.r, max(share.g, share.b)) * worth < 0.005) break;
        // Do segundo em diante, ou se um dos dois é fosco, os blocos bastam: a mancha esconde a diferença.
        if (turn == 1 || max(next.rough, rough) > 0.25) {
            sum += share * seenToward(frame, atlas, hit, next.flat, next.dir, next.rough, noise.y);
            break;
        }
        from = hit + next.flat * (0.004 + 0.0005 * went);
        dir = next.dir;
        rough = next.rough;
    }
    return float4(sum, 1);
}

// Só o que está a poucos metros da água aberta, e uma vez. No alfa, a certeza, que some no fim do alcance.
static const float nearWater = 40;
float4 alongRayNear(Frame* frame, uint atlas, uint depths, uint light, float3 from, float3 dir, float away, float2 noise) {
    Struck struck;
    if (!strikes(frame, from, dir, nearWater, noise.x, true, struck)) return 0;
    const float3 hit = from + dir * struck.far;
    const float point = 2 * length(frame.up.xyz) / max(sizeOf(depths).y, 1);
    Onward next;
    const float3 seen = struckColor(frame, atlas, struck, hit, dir, point * (away + struck.far), noise, true, onScreenToo(frame, depths, light, hit), 0.3, next);
    return float4(lerp(airToward(frame, dir), seen, 1 - frame.veil(hit)), smoothstep(nearWater, nearWater * 0.7, struck.far));
}

#endif

// O quanto os raios respondem por uma superfície. O bem fosco vê uma mancha larga, e para ela os blocos bastam.
// worth: que parte do reflexo chega ao olho. O que já é um pouco fosco e devolve quase nada também se contenta com eles.
float byRays(Frame* frame, float rough, float worth = 1) {
#ifdef RAYS
    const float least = 0.12 * saturate((rough - 0.1) / 0.15);
    if (any(frame.solids != 0)) return smoothstep(0.55, 0.45, rough) * (least > 0 ? smoothstep(least * 0.6, least, worth) : 1);
#endif
    return 0;
}

// O céu em um reflexo: o que é meio áspero, como o mar ao longe, vê uma mancha dele, e não as nuvens recortadas.
float3 skySpread(Frame* frame, float3 dir, float rough) {
    const float blur = smoothstep(0.1, 0.25, rough);
    if (blur <= 0 || frame.around.x == 0) return skyColor(frame, dir, false);
    const float3 soft = skyAround(frame, frame.fromHorizon(dir), rough * rough * 0.4);
    return blur >= 1 ? soft : lerp(skyColor(frame, dir, false), soft, blur);
}

// O que se vê de um ponto em uma direção, fora do que a tela achou. rough vai de 0, um espelho, a 1. depths e light são
// a tela, se ela está pronta para ler; senão, 0.
float3 seenAround(Frame* frame, uint depths, uint light, float3 at, float3 normal, float3 dir, float rough, float2 noise, float worth = 1) {
    const uint atlas = frame.bounce > 0 ? frame.grid.atlas : 0;
#ifdef RAYS
    const float fine = byRays(frame, rough, worth);
    if (fine > 0) {
        const float4 found = alongRay(frame, atlas, depths, light, at, normal, dir, rough, noise, worth);
        const float3 seen = found.a > 0 ? found.rgb : wetted(frame, at + normal * 0.01, dir, 2000, 0.05, skySpread(frame, dir, rough));
        if (fine >= 1) return seen;
        return lerp(seenToward(frame, atlas, at, normal, dir, rough, noise.y), seen, fine);
    }
#endif
    return seenToward(frame, atlas, at, normal, dir, rough, noise.y);
}

#endif
