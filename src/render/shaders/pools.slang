// A água de uma piscina, lago, rio ou tanque: o que se vê por baixo dela, a cor, o reflexo e a espuma da beira.
#include "render/shaders/around.slang"
#include "render/shaders/mirror.slang"
#include "render/shaders/pool.slang"
#include "render/shaders/sea.slang"
#include "render/shaders/sheet.slang"
#include "render/shaders/trace.slang"
#include "render/shaders/veil.slang"

struct Push {
    Frame* frame;
    Pool* pool;
    uint light;  // a cena sem a água
    uint depth;
    uint motion;
    uint normals;
    uint veiled;  // os transparentes já desenhados dentro dela; 0 = nenhum
    uint weather; // onde há nuvem; 0 = não há
};
[[vk::push_constant]] Push push;

struct Screen {
    float4 position : SV_Position;
    float2 uv;
};

[shader("vertex")]
Screen poolCopyVertex(uint vertex : SV_VulkanVertexID) {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return { float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1), uv };
}

struct Wet {
    float4 color : SV_Target0;
    float2 motion : SV_Target1;
    float depth : SV_Depth;
};

[shader("fragment")]
Wet poolCopyFragment(Screen in) {
    return { textures[push.light].SampleLevel(crisp, in.uv, 0), textures[push.motion].SampleLevel(crisp, in.uv, 0).xy, textures[push.depth].SampleLevel(crisp, in.uv, 0).r };
}

// A caixa, com as faces viradas para dentro: ficam só as de trás, que aparecem também com a câmera dentro dela.
[shader("vertex")]
float4 poolVertex(uint vertex : SV_VulkanVertexID) : SV_Position {
    static const uint corners[36] = { 0, 1, 3, 0, 3, 2, 4, 7, 5, 4, 6, 7, 0, 5, 1, 0, 4, 5, 2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 7, 3, 1, 5, 7 };
    const uint c = corners[vertex];
    Pool* pool = push.pool;
    const float3 side = float3((c & 1) != 0 ? 1 : -1, 0, (c & 4) != 0 ? 1 : -1) * pool.half;
    // Com o mundo redondo, a água baixa com a distância: a caixa vai até o canto mais baixo.
    const float farthest = length(push.frame.eye.xz - pool.at.xz) + length(pool.half.xz);
    const float high = (c & 2) != 0 ? pool.top : -pool.half.y - farthest * farthest * push.frame.bend * 0.5;
    return push.frame.onScreen(pool.at + pool.right * side.x + pool.up * high + pool.forward * side.z);
}

// Um raio, nos eixos da caixa. t conta metros à frente da câmera, como Frame::ahead.
struct Ray {
    float3 from;
    float3 way;
    float bow;    // quanto a água baixa pelo quadrado de t, com o mundo redondo
    // O lugar na água como ela é, plana.
    float3 at(float t) { return from + way * t + float3(0, bow * t * t, 0); }
};

float over(Heights heights, Ray ray, float t, float pixel) {
    const float3 p = ray.at(t);
    return p.y - heights.height(push.pool, p.xz, pixel);
}

// Onde o raio encontra a água. entered: pelo lado da caixa ou já dentro dela, e não pela face de cima.
bool meets(Ray ray, float2 range, float pixel, out float hit, out bool entered) {
    hit = range.x;
    const Heights heights = heightsOf(push.pool, pixel);
    entered = over(heights, ray, range.x, pixel) <= 0;
    if (entered) return true;
    if (ray.way.y >= 0 && ray.at(range.x).y > push.pool.top - 1e-4) return false;
    // Abaixo da onda mais baixa é água com certeza: só o trecho de cima precisa ser procurado.
    float last = range.y;
    if (ray.bow > 0) last = min(last, crossing(ray.from.y + push.pool.top, ray.way.y, ray.bow));
    else if (ray.way.y < 0) last = min(last, (-push.pool.top - ray.from.y) / ray.way.y);
    // Nenhuma onda sobe mais depressa que a inclinação de todas juntas: o vão até a água diz quanto se pode andar sem passar
    // por ela. Com metade da maior, uma crista rara é raspada, e nada se nota.
    const float steep = push.pool.ringCount > 0 ? 1 : 7 * push.pool.waves / push.pool.waveSize;
    const float across = length(ray.way.xz) * steep, near = pixel * 0.25;
    float t = range.x;
    for (uint i = 0; i < 12; ++i) {
        const float gap = over(heights, ray, t, pixel);
        hit = min(t, last);
        if (gap <= near) return true;
        const float fall = -ray.way.y - 2 * ray.bow * t;
        t += gap / max(fall + across, 1e-4);
        if (t >= last) {
            if (last >= range.y) return over(heights, ray, range.y, pixel) <= 0;
            t = last;
        }
    }
    // De raspão e longe sobra menos de um ponto.
    return hit < range.y;
}

float3 outward(float3 p) {
    Pool* pool = push.pool;
    return pool.right * p.x + pool.up * p.y + pool.forward * p.z;
}

float3 lets(float meters) { return lets(push.pool, meters); }

// O que há embaixo d'água, visto em um ponto da tela, com as linhas de luz que as ondas desenham.
float3 beneath(Frame* frame, float2 uv, float depth, float3 surfaceAt) {
    float3 color = textures[push.light].SampleLevel(smooth, uv, 0).rgb;
    if (depth <= 0) return color;
    const float3 at = frame.place(toScreen(uv), depth);
    const float under = dot(surfaceAt - at, push.pool.up);
    if (under <= 0) return color;
    color *= lets(under * 0.7);
    if (push.pool.waves <= 0 && push.pool.ringCount == 0 || any(frame.sunLight.xyz <= 0)) return color;
    const float3 normal = unfolded(textures[push.normals].SampleLevel(crisp, uv, 0).xy);
    const float lit = saturate(dot(normal, frame.sunFrom.xyz)) * sunlight(frame, at, normal);
    const float2 place = (at.xz + frame.sunFrom.xz / max(frame.sunFrom.y, 0.2) * under) * (1.6 / max(sqrt(push.pool.waveSize), 0.3));
    const float drawn = caustics(frame.noise, place - push.pool.flow * frame.time, frame.time * 1.3);
    return color * lerp(1, 0.8 + (drawn - 0.85) * 1.8, lit * saturate(under * 2.5));
}

[shader("fragment")]
Wet poolFragment(float4 position : SV_Position, bool front : SV_IsFrontFace) {
    if (!front) discard;
    Frame* frame = push.frame;
    Pool* pool = push.pool;
    const float2 size = sizeOf(push.light);
    const float2 uv = position.xy / size, screen = toScreen(uv);
    const bool deep = frame.eye.w > 0;
    const float2 straight = screen - frame.jitter;
    const float3 from = deep ? frame.eye.xyz : frame.eye.xyz + frame.right.xyz * straight.x + frame.up.xyz * straight.y;
    const float3 way = frame.ray(screen);
    Ray ray;
    ray.from = float3(dot(from - pool.at, pool.right), dot(from - pool.at, pool.up), dot(from - pool.at, pool.forward));
    ray.way = float3(dot(way, pool.right), dot(way, pool.up), dot(way, pool.forward));
    ray.bow = dot(way.xz, way.xz) * frame.bend * 0.5;
    // O trecho do raio dentro da caixa.
    const float3 low = float3(-pool.half.x, -pool.half.y, -pool.half.z), high = float3(pool.half.x, pool.top, pool.half.z);
    const float3 slow = select(abs(ray.way) < 1e-7, 1e-7, ray.way);
    const float3 a = (low - ray.from) / slow, b = (high - ray.from) / slow;
    float3 first = min(a, b), then = max(a, b);
    if (ray.bow > 0) {
        // A face de cima é curva: o raio entra por ela e, de raspão, pode sair por ela mesma.
        const float above = ray.from.y - pool.top;
        const float inside = max(ray.way.y * ray.way.y - 4 * ray.bow * above, 0);
        first.y = above > 0 ? crossing(above, ray.way.y, ray.bow) : 0;
        then.y = min((sqrt(inside) - ray.way.y) / (2 * ray.bow), crossing(ray.from.y + pool.half.y, ray.way.y, ray.bow));
    }
    float2 range = float2(max(max(first.x, first.y), first.z), min(min(then.x, then.y), then.z));
    range.x = max(range.x, deep ? frame.eye.w : -frame.forward.w);
    if (range.x >= range.y) discard;
    const float depth = textures[push.depth].SampleLevel(crisp, uv, 0).r;
    const float solid = depth > 0 ? frame.ahead(depth) : 1e6;
    if (range.x >= solid) discard;
    const float slant = length(way);
    const float pixel = (deep ? max(range.x, 0.1) : 1) * length(frame.up.xyz) * 2 / size.y;
    float hit;
    bool entered;
    if (!meets(ray, float2(range.x, min(range.y, solid)), pixel, hit, entered)) discard;
    const float3 inside = ray.at(hit);
    const float3 at = from + way * hit;
    const float3 toEye = -way / slant;
    // De raspão, um ponto da tela cobre muito mais água do que de cima.
    const float broad = pixel * rsqrt(max(abs(dot(toEye, pool.up)), 0.02));
    float lost, crest;
    const float3 wave = waveAt(pool, inside.xz, broad, lost, crest);
    const float2 across = ray.way.xz * rsqrt(max(dot(ray.way.xz, ray.way.xz), 1e-9));
    const float2 ruffled = entered ? 0 : ripples(pool, frame.rippled, inside.xz - pool.flow * frame.time, across.yx * float2(-1, 1) * pixel * 1.6, across * broad * 1.6, lost);
    // O que a distância apaga da onda alarga o reflexo, em vez de cintilar.
    const float spread = sqrt(lost), rough = clamp(sqrt(spread), 0.07, 0.6);
    // Ondinhas finas demais para terem altura.
    const float fine = saturate(1.5 - pixel * 30) * min(pool.waves * 4, 0.12);
    const float2 grain = fine > 0 ? bumps(float3((inside.xz - pool.flow * frame.time) * 5, frame.time * 0.8)).yz * fine : 0;
    const float2 rolls = ray.way.xz * (hit * frame.bend);  // e o próprio mar se inclina ao se afastar
    const float3 normal = outward(normalize(float3(-wave.y - grain.x - ruffled.x + rolls.x, 1, -wave.z - grain.y - ruffled.y + rolls.y)));

    // Por onde a luz segue depois de entrar, e o que ela encontra.
    float2 there = uv;
    float shown = depth, end = min(solid, range.y), closed = 0;
    float4 mirrored = 0;
    const float3 floor = frame.place(screen, depth);
    if (!entered) {
        const float under = depth > 0 ? max(dot(at - floor, pool.up), 0) : pool.half.y;
        const float3 bent = refract(-toEye, normal, 0.75);
        const float4 p = frame.onScreen(at + bent * min(under / max(-dot(bent, pool.up), 0.15), pool.half.y * 2));
        // Fora da tela não há o que ler: perto da borda o desvio some aos poucos, em vez de repetir o ponto dela em um risco.
        const float2 bend = float2(p.x / p.w * 0.5 + 0.5, 0.5 - p.y / p.w * 0.5) - uv;
        const float2 room = select(bend > 0, 1 - 0.5 / size - uv, uv - 0.5 / size) / max(abs(bend), 1e-6);
        const float2 moved = uv + bend * smoothstep(0.25, 2.25, min(room.x, room.y));
        // Se ali há algo na frente da água, vale o ponto mais longe, no mesmo rumo, em que ainda não há.
        float good = 0, bad = p.w > 0 ? 1 : 0;
        for (uint i = 0; i < 9 && bad > 0; ++i) {
            const float share = i == 0 ? 1 : (good + bad) / 2;
            const float seen = textures[push.depth].SampleLevel(crisp, lerp(uv, moved, share), 0).r;
            if (seen <= 0 || frame.ahead(seen) > hit) good = share;
            else bad = share;
            if (good == 1) break;
        }
        there = lerp(uv, moved, good);
        shown = textures[push.depth].SampleLevel(crisp, there, 0).r;
        end = shown > 0 ? frame.ahead(shown) : 1e6;
        end = min(end, max(range.y, hit));
    } else if (ray.way.y > 0) {
        // Sai por cima. De baixo, a face da água ondula o que se vê e, de lado, só reflete o fundo.
        const float leaves = max(-ray.from.y / ray.way.y, hit);
        if (leaves < min(solid, range.y)) {
            const float2 out2 = ray.at(leaves).xz;
            const float3 ceiling = outward(normalize(float3(-waveAt(pool, out2, pixel).yz, 1).xzy));
            const float3 bent = ceiling - pool.up;
            const float2 moved = clamp(uv + float2(dot(bent, normalize(frame.right.xyz)), -dot(bent, normalize(frame.up.xyz))) * 0.25, 0.5 / size, 1 - 0.5 / size);
            const float seen = textures[push.depth].SampleLevel(crisp, moved, 0).r;
            if (seen <= 0 || frame.ahead(seen) > leaves) there = moved;
            closed = smoothstep(0.74, 0.6, dot(-toEye, ceiling));
            shown = 0;
            if (closed > 0) {
                const float3 found = alongScreen(frame, push.depth, push.normals, from + way * leaves - pool.up * 0.02, reflect(-toEye, -ceiling), 0.5);
                mirrored = float4(textures[push.light].SampleLevel(smooth, found.xy, 0).rgb * lets(1.5), found.z);
            }
        }
        end = min(end, leaves);
    }
    float meters = max(end - hit, 0) * slant;
    if (!entered && shown > 0) {
        // Por onde a luz desce depois de dobrar: medido até o ponto que a tela mostra ali, mudaria em degraus em volta
        // do que está na frente.
        const float down = max(-dot(refract(-toEye, normal, 0.75), pool.up), 0.3);
        meters = min(clamp(dot(at - frame.place(toScreen(there), shown), pool.up), 0, pool.half.y) / down, meters);
    }
    const Sunken sunken = sunkenAt(frame, push.veiled, there);
    if (sunken.cover > 0) {
        const float down = entered ? 1 : max(-dot(refract(-toEye, normal, 0.75), pool.up), 0.3);
        const float before = entered ? distance(sunken.at, at) : max(dot(at - sunken.at, pool.up), 0) / down;
        meters = lerp(meters, min(meters, before), sunken.cover);
    }
    const float veil = 1 - exp(-meters / pool.clear);
    // Em água funda o fundo não aparece: nem as linhas de luz nele, nem a sombra.
    const float3 bottom = veil > 0.997 ? 0 : beneath(frame, there, shown, at + pool.up * (entered ? wave.x - inside.y : 0));

    // Água aberta: o que ela reflete está quase sempre na tela, e a luz dela é a do céu. Igual a openWater em passes/pools.cpp.
    const bool wild = pool.waveSize > 8;
    // A luz que a própria água espalha: a do céu e a que rebate, a do sol e a das lâmpadas.
    const float4 now = frame.clip.apply(at);
    const float3 open = pool.up;
    const float3 above = at + pool.up * (entered ? max(wave.x - inside.y, 0) : 0);
    float3 around = openLight(frame, open);
    if (frame.bounce > 0 && !wild) {
        const float4 cone = alongCone(frame, frame.grid.atlas, above + open * (frame.grid.cells[0] * 0.2), open, open, 1.2, 0.5);
        around = lerp(around, cone.rgb + around * cone.a, frame.bounce);
    }
    const float3 sun = frame.sunLight.xyz * sunlight(frame, above, open);
    Shine shine = { toEye, rough, 0.02, 0 };
    const float3 lamps = fromLamps(frame, now, at, normal, 1, shine);
    const float buried = entered ? max(wave.x - inside.y, 0) : 0;
    const float3 fill = pool.color * (around * 0.75 + sun * (0.35 * saturate(frame.sunFrom.y)) + lamps * 0.6) * lets(buried);
    float3 color = lerp(bottom, lerp(fill, mirrored.rgb, mirrored.a), closed) * lets(meters) * (1 - veil) + fill * veil;
    float clearness = saturate(1 - veil);

    if (!entered) {
        const float3 facing = dot(normal, toEye) < 0.02 ? normalize(normal + toEye * (0.02 - dot(normal, toEye))) : normal;
        float3 dir = reflect(-toEye, facing);
        // De raspão só se veem as faces viradas para cá, que refletem mais alto no céu.
        dir += pool.up * (spread * 0.9);
        dir = normalize(dir + pool.up * max(0.03 - dot(dir, pool.up), 0));
        const float noise = frac(pattern(uint2(position.xy)) + frame.turn * 0.7549);
        const float mirror = returned(0.02, max(rough, 0.05), saturate(dot(facing, toEye))).x;
        // Um raio acha tudo, e a cor da tela já serve onde ele bate: procurar nela antes seria pagar duas vezes.
        float3 found = 0;
        if (wild) found = mirror < 0.035 ? 0 : alongWater(frame, push.depth, at + pool.up * 0.01, dir, hit, 0.35 + noise * 0.3);
        else if (byRays(frame, 0.05) <= 0) found = alongScreen(frame, push.depth, push.normals, at + pool.up * 0.01, dir, noise);
        float4 close = 0;
#ifdef RAYS
        // O que passa rente à água mostra nela a barriga, que a tela não tem: perto da câmera, um raio curto o encontra.
        const float near = wild && mirror >= 0.035 && any(frame.solids != 0) ? smoothstep(100, 70, hit) : 0;
        if (near > 0) close = alongRayNear(frame, frame.bounce > 0 ? frame.grid.atlas : 0, push.depth, push.light, at + pool.up * 0.02, dir, hit, float2(frac(noise * 3), noise)) * near;
#endif
        const float hidden = sheetAlong(frame, push.weather, at, dir);
        float3 seen = 0;
        // De cima quase nada volta: só a cor do céu já basta.
        if (mirror < 0.035) seen = skyColor(frame, dir, false);
        else if (wild && found.z < 1) seen = seenToward(frame, frame.bounce > 0 ? frame.grid.atlas : 0, at, pool.up, dir, max(rough, 0.05), noise) * (1 - found.z);
        else if (found.z < 1) seen = seenAround(frame, push.depth, push.light, at, pool.up, dir, max(rough, 0.05), float2(frac(noise * 3), noise), mirror) * (1 - found.z);
        if (hidden > 0) seen = lerp(seen, sheetColor(frame), hidden * (1 - found.z));
        if (mirror >= 0.035 && found.z > 0) seen += textures[push.light].SampleLevel(smooth, found.xy, 0).rgb * found.z;
        seen = lerp(seen, close.rgb / max(close.a, 1e-4), close.a);
        // A luz do sol atravessa a crista fina e a acende por dentro.
        color += pool.color * float3(0.6, 1.5, 1.3) * sun * (pow(saturate(dot(-toEye, frame.sunFrom.xyz)), 3) * saturate(crest * 1.6) * (1 - mirror));
        color = lerp(color, seen, mirror);
        color += shine.sum + sun * glint(shine, facing, frame.sunFrom.xyz) * (1 - sheetAlong(frame, push.weather, at, frame.sunFrom.xyz));
        clearness *= 1 - mirror;
        // Na beira e em volta do que está nela, a água rasa junta espuma.
        // Conta a distância até a superfície dali: em uma parede, de lado, e não o que há de fundo abaixo.
        const float under = depth > 0 ? dot(at - floor, pool.up) : 1e6;
        const float3 wall = unfolded(textures[push.normals].SampleLevel(crisp, uv, 0).xy);
        // Em uma parede em pé, só um fio.
        const float shallow = under < pool.foam ? max(abs(dot(at - floor, wall)) * lerp(2.2, 1, abs(dot(wall, pool.up))), under * 0.55) : 1e6;
        if (pool.foam > 0 && shallow < pool.foam) {
            // Uma faixa larga, como a de uma rocha no mar, tem bolhas e rasgos do tamanho dela.
            const float broadly = max(pool.foam * 0.45, 1);
            const float2 drift = (inside.xz - pool.flow * frame.time) * 3 / broadly;
            const float2 near = cells(frame.noise, drift + wave.yz, frame.time * 1.2 / broadly);
            const float ripped = (layers(frame.noise, float3(inside.xz / (broadly * 2), frame.time * 0.25)) - 0.5) * 1.6;
            const float rim = 1 - shallow / pool.foam + ripped * saturate(pool.foam - 1);
            const float lace = smoothstep(0.45, 0.05, (near.y - near.x) - rim * 0.45) * smoothstep(0, 0.45, rim) * 0.8;
            color = lerp(color, 0.85 * (around + sun * saturate(dot(normal, frame.sunFrom.xyz)) + lamps * 0.5), lace * 0.9);
            clearness *= 1 - lace;
        }
        // Mar grosso quebra nas cristas.
        const float rage = smoothstep(0.35, 1.2, pool.waves);
        if (rage > 0 && pool.foam > 0 && crest > -0.1) {
            const float2 blown = inside.xz / 23 + frame.time * float2(0.011, 0.006), wide = across * broad / 23, thin = across.yx * float2(-1, 1) * pixel / 23;
            const float torn = textures[frame.rippled].SampleGrad(tiled, blown, thin, wide).b * 0.6 + textures[frame.rippled].SampleGrad(tiled, blown.yx * 3.7, thin.yx * 3.7, wide.yx * 3.7).b * 0.4;
            const float cap = smoothstep(0.2, 0.42, crest + (torn - 0.5) * 0.6) * smoothstep(0.45, 0.68, torn) * rage;
            color = lerp(color, 0.75 * (around + sun * saturate(dot(normal, frame.sunFrom.xyz)) + lamps * 0.5), cap);
            clearness *= 1 - cap;
        }
    } else if (ray.at(range.x).y > wave.x - max(pixel * 2.5, 0.025) && range.x > (deep ? frame.eye.w * 1.01 : -frame.forward.w)) {
        // Vista de lado, um fio claro marca a linha d'água.
        color = lerp(color, around + sun * 0.5 + lamps * 0.5, 0.45);
    }
    const float4 before = frame.past.clip.apply(frame.past.rounded(frame.unrounded(at)));
    const float2 motion = clearness > 0.5 ? textures[push.motion].SampleLevel(crisp, there, 0).xy : moved(now, before);
    const float4 place = frame.onScreen(at);
    return { float4(throughAir(frame, color, at), lerp(0.3, 0.6, clearness)), motion, place.z / place.w };
}
