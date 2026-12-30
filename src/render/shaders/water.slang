// O mar e a onda: a malha varrida, a luz que a atravessa, a espuma e o borrifo.
#define SUNK sunk
#include "render/shaders/around.slang"
#include "render/shaders/grid.slang"
#include "render/shaders/sky.slang"
#include "render/shaders/veil.slang"
#include "render/shaders/wave.slang"

struct Push {
    Frame* frame;
    uint light;  // a cena sem a água
    uint depth;
    uint motion;
    uint waves;  // quantas ondas
    uint veiled; // os transparentes já desenhados dentro dela; 0 = nenhum
    uint nearest;  // a profundidade do que está mais perto da câmera no lábio que se desfaz
    uint part;     // o que desenhar dele: 0 = as faces de costas atrás do mais perto; 1 = as de frente atrás dele; 2 = o mais perto
};
[[vk::push_constant]] Push push;

// Está dentro da água de alguma onda? Por cima de um lugar no ar, a superfície passa nenhuma ou duas vezes: a face de
// cima e a de baixo do lábio.
bool sunk(float3 at) {
    for (uint w = 0; w < push.waves; ++w) {
        Water* water = push.frame.water + w;
        const float3 own = float3(water.facing * at.x - water.aside * at.z, at.y, water.aside * at.x + water.facing * at.z);
        if (own.z < water.low || own.z > water.high) continue;
        const float age = ageAt(water, own.x).x;
        const float2 p = float2(own.z - water.at.z, own.y - water.at.y);
        const uint pieces = (water.points - 1) * 2;
        float2 before = section(water, 0, age).value.xy;
        bool above = p.x < before.x && before.y > p.y;
        for (uint i = 1; i <= pieces; ++i) {
            const float2 now = section(water, float(i) * 0.5, age).value.xy;
            if ((before.x > p.x) != (now.x > p.x) && lerp(before.y, now.y, (p.x - before.x) / (now.x - before.x)) > p.y) above = !above;
            before = now;
        }
        if (p.x >= before.x && before.y > p.y) above = !above;
        if (above) return true;
    }
    return false;
}

// --- A água vista pelo sol ---

[shader("vertex")]
float4 waterShadowVertex(uint vertex : SV_VulkanVertexID, uint wave : SV_VulkanInstanceID) : SV_Position {
    Water* water = push.frame.water + wave;
    const float2 grid = gridAt(water, vertex);
    return water.sun.matrix.apply(surface(push.frame, wave, grid.x, grid.y).at);
}

[shader("fragment")]
void waterShadowFragment() {}

// --- A cena sem a água, para vê-la por baixo ---

struct Screen {
    float4 position : SV_Position;
    float2 uv;
};

[shader("vertex")]
Screen underVertex(uint vertex : SV_VulkanVertexID) {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return { float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1), uv };
}

struct Under {
    float4 color : SV_Target0;
    float2 motion : SV_Target1;
    float depth : SV_Depth;
};

[shader("fragment")]
Under underFragment(Screen in) {
    return { textures[push.light].SampleLevel(crisp, in.uv, 0), textures[push.motion].SampleLevel(crisp, in.uv, 0).xy, textures[push.depth].SampleLevel(crisp, in.uv, 0).r };
}

// --- A água ---

struct Varying {
    float4 position : SV_Position;
    float3 at;
    float3 normal;
    float3 traits;
    float2 skin;
    float foam;
    float4 now;
    float4 then;
};

[shader("vertex")]
Varying waterVertex(uint vertex : SV_VulkanVertexID, uint wave : SV_VulkanInstanceID) {
    const float2 grid = gridAt(push.frame.water + wave, vertex);
    const WaveSkin s = surface(push.frame, wave, grid.x, grid.y);
    Frame* past = push.frame.past;
    const float3 before = past.sea != 0 ? surfaceBefore(past, wave, s, grid.x, grid.y) : s.at;
    return { push.frame.onScreen(s.at), s.at, s.normal, s.traits, s.skin, s.foam, push.frame.clip.apply(s.at),
             past.clip.apply(before) };
}

// A inclinação das ondinhas. As menores que um ponto da tela somem, para não chiar.
float2 ripples(float2 p, float time, float pixel, float calm) {
    float2 slope = 0;
    float size = 0.32;
    float strength = 0.21;
    float2 at = p;
    for (int i = 0; i < 5; ++i) {
        const float seen = saturate(1.6 - pixel * size * 3);
        const float4 n = bumps(float3(at * size * float2(0.7, 1.25), time * (0.35 + 0.2 * i) + i * 7.7));
        slope += n.yz * float2(0.7, 1.25) * (strength * seen * (i < 2 ? 1 : calm));
        at = float2(at.x * 0.8 - at.y * 0.6, at.x * 0.6 + at.y * 0.8) + 3.1;
        size *= 2.1;
        strength *= 0.72;
    }
    return slope;
}

// Quanto de espuma há em um ponto, de 0 a 1, e a altura dela. cover 1 é tudo branco; no meio, uma renda de fios.
float2 lace(uint table, float2 p, float cover, float time, float pixel) {
    if (cover <= 0.01) return 0;
    const float2 bend = float2(layers(table, float3(p * 0.5, time * 0.07)), layers(table, float3(p.yx * 0.5 + 8, time * 0.07))) - 0.5;
    const float2 q = p + bend * 2.6;
    const float2 wide = cells(table, q * float2(1.05, 0.7), time * 0.35);
    const float2 thin = cells(table, q * float2(3.4, 2.4) + 5, time * 0.5);
    const float web = max(1 - (wide.y - wide.x) * 1.9, (1 - (thin.y - thin.x) * 1.7) * 0.8);
    const float patches = layers(table, float3(p * 0.42, 4.4 + time * 0.03));
    const float torn = layers(table, float3(p * 1.7, 1.2 + time * 0.1));
    // De perto a beirada se desmancha em bolhas de vários tamanhos; de longe elas são menores que um ponto.
    const float near = saturate(1 - pixel * 22);
    float fizz = 0;
    if (near > 0) {
        const float grain = layers(table, float3(q * 6.5, 2.7 + time * 0.2));
        const float2 holes = cells(table, q * 9 + grain * 2.2, time);
        fizz = (grain - 0.5) * 0.7 + (0.22 - (holes.y - holes.x)) * 0.35;
    }
    // Pouca espuma são fios; muita, placas com furos.
    const float plates = lerp(0.24, 0.44, cover);
    const float level = web * (0.86 - plates) + smoothstep(0.3, 0.72, patches) * plates + (torn - 0.5) * 0.75 + 0.08 + fizz * 0.5 * near;
    const float soft = 0.1 + saturate(pixel * 1.5) * 0.3;
    const float edge = lerp(1.06, 0.02, pow(cover, 0.75));
    // A fina deixa ver a água por baixo.
    const float full = lerp(0.62, 1, smoothstep(0.15, 0.6, cover));
    return float2(smoothstep(edge - soft, edge + soft * lerp(3, 1, cover), level) * full, saturate(level - edge + 0.25));
}

struct Trace {
    float cover;   // espuma
    float2 slope;  // quanto o sulco inclina a superfície
};

// O rastro em um ponto da água.
Trace wakeAt(Water* water, float2 p) {
    Trace none = {};
    if (any(p < water.wakeArea.xy) || any(p > water.wakeArea.zw)) return none;
    float cover = 0;
    float deepest = 0;
    float2 slope = 0;
    for (uint i = 0; i < water.wakeCount; ++i) {
        const Wake a = water.wakes[i];
        if (a.joined == 0) continue;
        const Wake b = water.wakes[i + 1];
        const float2 path = b.at - a.at;
        const float t = saturate(dot(p - a.at, path) / max(dot(path, path), 1e-6));
        const float2 away = p - (a.at + path * t);
        const float far = length(away);
        const float time = lerp(a.time, b.time, t);
        const float wide = lerp(a.breadth, b.breadth, t) + time * 0.22;
        const float d = far / wide;
        if (d > 2) continue;
        // Um miolo revolto que se desfaz e, dos lados, a água que a prancha empurrou, abrindo em V.
        const float fade = lerp(a.strength, b.strength, t) * exp(-time * 0.55);
        const float core = exp(-d * d * 2.2) * exp(-time * 0.8);
        const float arm = (d - 1) * 3.4;
        const float arms = exp(-arm * arm) * 0.7;
        const float here = fade * max(core, arms);
        cover = max(cover, here);
        const float groove = fade * exp(-time * 0.6) * exp(-d * d) * d;
        if (groove > deepest) {
            deepest = groove;
            slope = away / max(far, 1e-4) * (groove * 0.9);
        }
    }
    return { cover, slope };
}

// O que está perto da água e aparece no reflexo: anda pelo raio até ele passar por trás de algo na tela.
float4 mirrored(Varying in, float3 bounce) {
    Frame* frame = push.frame;
    if (frame.eye.w <= 0) return 0;
    const float start = (pattern(uint2(in.position.xy)) + frame.turn * 0.618) % 1.0;
    float went = 0.03;
    for (int i = 0; i < 22; ++i) {
        const float stride = 0.03 + went * 0.16;
        const float at = went + stride * start;
        const float4 p = frame.onScreen(in.at + bounce * at);
        const float2 uv = float2(p.x, -p.y) / p.w * 0.5 + 0.5;
        if (p.w <= 0 || any(abs(uv - 0.5) > 0.5)) return 0;
        const float depth = textures[push.depth].SampleLevel(crisp, uv, 0).r;
        const float behind = p.w - frame.ahead(max(depth, 1e-6));
        if (depth > 0 && behind > 0 && behind < stride * 1.5 + 0.12) {
            // O passo é largo: volta até o ponto exato em que o raio encosta.
            float before = at - stride, after = at;
            float2 hit = uv;
            for (int j = 0; j < 5; ++j) {
                const float middle = (before + after) * 0.5;
                const float4 q = frame.onScreen(in.at + bounce * middle);
                const float2 there = float2(q.x, -q.y) / q.w * 0.5 + 0.5;
                const float wall = textures[push.depth].SampleLevel(crisp, there, 0).r;
                if (wall > 0 && q.w > frame.ahead(max(wall, 1e-6))) { after = middle; hit = there; }
                else before = middle;
            }
            // O raio sobe: a parte de um barco que está debaixo da água não é o que ele encontra.
            if (frame.place(float2(hit.x * 2 - 1, 1 - hit.y * 2), textures[push.depth].SampleLevel(crisp, hit, 0).r).y < in.at.y + 0.05) return 0;
            const float2 edge = smoothstep(0.5, 0.42, abs(uv - 0.5));
            return float4(textures[push.light].SampleLevel(smooth, hit, 0).rgb, edge.x * edge.y);
        }
        went += stride;
    }
    return 0;
}

float schlick(float facing) {
    return 0.02 + 0.98 * pow(1 - saturate(facing), 5);
}

// O que a água devolve de dentro dela: o fundo, tingido, e a cor própria.
struct Inside {
    float3 color;
    float clear;    // quanto do que se vê é o fundo
    float2 motion;  // e quanto ele andou na tela
};

Inside inside(Varying in, float3 normal, float3 toEye, float3 sunHere, float3 lamps, float2 uv) {
    Frame* frame = push.frame;
    Water* water = frame.water;
    // Onde a parede é fina o sol a atravessa e ela acende.
    const float thin = 1 / (1 + pow(in.traits.x / (water.clarity * 0.6), 2));
    // A refração desloca o que se vê; se o deslocamento pega algo na frente da água, volta ao ponto certo.
    const float2 shift = (normal.xz - in.normal.xz) * lerp(0.09, 0.2, thin) + in.normal.xz * 0.02;
    float2 at = clamp(uv + shift, 0.001, 0.999);
    float depth = textures[push.depth].SampleLevel(crisp, at, 0).r;
    // E o que está logo atrás da superfície quase não sai do lugar: só o fundo distante anda tudo isso.
    const float room = depth > 0 ? distance(frame.place(float2(at.x * 2 - 1, 1 - at.y * 2), depth), in.at) : 100;
    if (depth > in.position.z || room < 1.2) {
        at = clamp(uv + shift * (depth > in.position.z ? 0 : saturate(room * 0.25)), 0.001, 0.999);
        depth = textures[push.depth].SampleLevel(crisp, at, 0).r;
        if (depth > in.position.z) {
            at = uv;
            depth = textures[push.depth].SampleLevel(crisp, at, 0).r;
        }
    }
    float3 floor = frame.place(float2(at.x * 2 - 1, 1 - at.y * 2), depth);
    // O que boia mais adiante, na tona, o olhar que entra aqui não alcança: ele já desceu mais que isso.
    const float down = toEye.y / max(length(toEye.xz), 1e-3);
    if (depth > 0 && in.normal.y > 0.7 && in.at.y - floor.y < 0.5 * down * distance(floor.xz, in.at.xz)) {
        at = uv;
        depth = textures[push.depth].SampleLevel(crisp, at, 0).r;
        floor = frame.place(float2(at.x * 2 - 1, 1 - at.y * 2), depth);
    }
    // A luz dobra ao entrar: na parede ela segue para dentro da onda; no plano, quase direto ao fundo.
    const float3 bent = refract(-toEye, normalize(in.normal), 0.75);
    float under = in.at.y - water.at.y + water.seabed;
    if (depth > 0) under = min(under, max(in.at.y - floor.y, 0));
    // O fundo não é liso: há manchas mais fundas e mais rasas.
    const float patches = layers(frame.noise, float3(in.at.xz * 0.028, 2.2));
    float path = min(under / max(-bent.y, 0.06), 90) * lerp(1, 0.62 + 0.85 * smoothstep(0.38, 0.66, patches), saturate(under * 0.4));
    // O transparente se vê pela água que há até ele, e não até o que está atrás.
    const Sunken sunken = sunkenAt(frame, push.veiled, at);
    path = lerp(path, min(path, distance(in.at, sunken.at)), sunken.cover);
    const float3 bottom = textures[push.light].SampleLevel(smooth, at, 0).rgb;
    const float3 through = clearance(water, path);

    // No lábio, a água cheia de bolhas é leitosa: a costa aparece através dela, mas sem nitidez.
    const float haze = 1 - exp(-path / (water.clarity * 1.6)) * (1 - 0.5 * thin);
    const float deep = 1 - exp(-pow(path / (water.clarity * 2.7), 1.6));
    const float3 own = lerp(water.shallow, water.deep, saturate(deep * (1 - thin * 0.85)));
    const float against = saturate(dot(-toEye, frame.sunFrom.xyz) * 0.5 + 0.5);
    const float open = in.traits.y;
    const float3 fill = frame.skyLight.xyz * lerp(0.4, 0.9, open) + frame.sunLight.xyz * 0.05 + sunHere * 0.21 + lamps * 0.6;
    const float3 glow = water.shallow * frame.sunLight.xyz * (thin * (0.16 + 0.5 * against * against));
    const float3 shown = bottom * through * (1 - haze);
    const float3 color = shown + own * fill * haze + glow * haze;
    const float3 weight = float3(0.2126, 0.7152, 0.0722);
    const float clear = depth > 0 ? dot(shown, weight) / max(dot(color, weight), 1e-4) : 0;
    return { color, clear, textures[push.motion].SampleLevel(crisp, at, 0).xy };
}

// Quanto do sol chega à superfície.
float sunOn(float3 at, float3 normal, float3 sway, float2 jitter) {
    Frame* frame = push.frame;
    Water* water = frame.water;
    // Onde a parede fica rasante ao sol, a sombra dela mesma deixaria passar uma linha de luz.
    const float facing = smoothstep(0, 0.14, dot(normal, frame.sunFrom.xyz));
    if (facing <= 0) return 0;
    ShadowView wide = water.sun;
    const float texel = wide.texel.x * wide.matrix.apply(at).w;
    wide.texel.z = max(wide.texel.z, 0.2 / texel);
    const float3 crest = water.crest();
    const float3 across = normalize(crest - normal * dot(crest, normal));
    const float3 loose = at + sway * 0.8 + (across * jitter.x + cross(across, normal) * jitter.y) * 0.2;
    return facing * lit(water.shadow, wide, loose + normal * 0.06, normal) * sunlight(frame, at, normal);
}

// O lábio que passa rente à câmera, entre ela e o que ela olha, se desfaz: tomaria a tela.
float inTheWay(Varying in) {
    Frame* frame = push.frame;
    if (frame.barred <= 0) return 0;
    const float3 away = in.at - frame.eye.xyz;
    const float far = length(away);
    const float near = smoothstep(0.72, 0.5, far / max(frame.subject, 0.1));
    const float central = smoothstep(0.42, 0.6, dot(away / max(far, 1e-3), normalize(frame.forward.xyz)));
    return near * central * smoothstep(1.4, 0.7, in.traits.x) * frame.barred;
}

Painted waterSeen(Varying in) {
    Frame* frame = push.frame;
    float2 motion = moved(in.now, in.then);
    Water* water = frame.water;
    const float3 toEye = frame.eye.w > 0 ? normalize(frame.eye.xyz - in.at) : -normalize(frame.forward.xyz);
    float3 normal = normalize(in.normal);
    if (dot(normal, toEye) < 0) normal = normalize(normal - toEye * (dot(normal, toEye) * 1.02));
    if (frame.shapes != 0) {
        const float3 sun = frame.sunLight.xyz * sunOn(in.at, normal, 0, 0);
        const float3 light = ambient(frame, normal) * (0.4 + 0.6 * in.traits.y);
        return { float4((light + sun * saturate(dot(normal, frame.sunFrom.xyz))) * 0.5, 0), motion };
    }
    const float2 dx = ddx(in.skin), dy = ddy(in.skin);
    const float pixel = max(length(dx), length(dy));
    const float far = length(frame.eye.xyz - in.at);

    // As ondinhas inclinam a superfície nos dois sentidos dela.
    // Na parede elas se esticam para cima, puxadas pela onda.
    const float steep = saturate(1 - normal.y);
    const Trace wake = wakeAt(water, in.skin);
    // E o movimento dela risca a parede de baixo a cima, em sulcos compridos.
    const float4 drawn = bumps(float3(in.skin.x * 2.3 + in.skin.y * 0.35, in.skin.y * 0.2, frame.time * 0.25)) + bumps(float3(in.skin.x * 5.1 + in.skin.y * 0.8, in.skin.y * 0.42, 7 + frame.time * 0.4)) * 0.5;
    const float grooves = drawn.y * smoothstep(0.12, 0.7, steep) * 0.16 * saturate(1.4 - pixel * 6);
    const float2 slope = wake.slope + float2(grooves, 0) + ripples(in.skin * float2(1 + steep * 0.5, 1 - steep * 0.55), frame.time, pixel, 1) *
                         float2(1, 1 - steep * 0.6);
    const float3 crest = water.crest();
    const float3 across = normalize(crest - normal * dot(crest, normal));
    const float3 down = cross(across, normal);
    const float3 waved = normalize(normal - (across * slope.x + down * slope.y));

    const float2 noise = frac(52.9829189 * frac(dot(in.position.xy, float2(0.06711056, 0.00583715))) + frame.time * float2(37.1, 45.4));
    // A luz se espalha dentro da água: a beirada da sombra da onda é larga e acompanha as ondinhas.
    const float sunlit = sunOn(in.at, normal, across * slope.x + down * slope.y, noise - 0.5);
    const float3 sun = frame.sunLight.xyz * sunlit;
    const float2 uv = in.position.xy / sizeOf(push.light);
    Shine shine = { toEye, lerp(0.12, 0.35, saturate(pixel * 6)), 0.02, 0 };
    const float3 lamps = fromLamps(frame, in.now, in.at, waved, 1, shine);
    const Inside deep = inside(in, waved, toEye, sun, lamps, uv);
    float3 color = deep.color * (1 + clamp(grooves * 1.3, -0.22, 0.4));

    // Reflexo do céu e do sol. Dentro do tubo o céu quase não aparece.
    float3 bounce = reflect(-toEye, waved);
    bounce.y = abs(bounce.y);
    const float mirror = schlick(dot(waved, toEye));
    float3 seen = lerp(water.shallow * frame.skyLight.xyz * 0.8, skyMirrored(frame, bounce), saturate(in.traits.y * 1.25));
    if (mirror > 0.03) {
        // Os raios acham tudo; sem eles, a tela, e fora dela os blocos em volta.
        bool traced = false;
#ifdef RAYS
        traced = any(frame.solids != 0);
        if (traced) {
            const uint blocks = frame.bounce > 0 ? frame.grid.atlas : 0;
            // As ondinhas inclinam o reflexo, mas ele não entra na água de onde sai.
            const float3 out = normalize(in.normal);
            const float3 way = normalize(bounce + out * max(0.02 - dot(bounce, out), 0));
            const float4 found = alongRay(frame, blocks, push.depth, push.light, in.at, out, way, 0.1, noise);
            if (found.a > 0) seen = found.rgb;
        }
#endif
        const float4 near = traced ? float4(0) : mirrored(in, bounce);
        if (!traced && near.a < 1 && frame.bounce > 0 && frame.grid.atlas != 0 && mirror > 0.06) {
            const float4 around = alongCone(frame, frame.grid.atlas, in.at + in.normal * (frame.grid.cells[0] * 1.2), normalize(in.normal), bounce, 0.12, noise.x);
            seen = around.rgb + seen * around.a;
        }
        seen = lerp(seen, near.rgb, near.a);
    }
    color = lerp(color, seen, mirror * 0.9);
    const float spark = saturate(dot(bounce, frame.sunFrom.xyz));
    const float wide = saturate(pixel * 6);
    color += sun * (pow(spark, lerp(900, 120, wide)) * lerp(16, 2, wide) + pow(spark, 40) * 0.07) + shine.sum;

    // Bolhas logo abaixo clareiam a água; a espuma por cima a cobre.
    const float cover = saturate(in.foam);
    const float bubbles = lace(frame.noise, in.skin * 0.8 + slope * 0.5 + 1.7, cover * 0.95, frame.time * 0.8, pixel + 0.35).x;
    const float3 day = frame.skyLight.xyz * lerp(0.55, 1, in.traits.y) + frame.groundLight.xyz * 0.4 + lamps;
    color = lerp(color, (water.shallow * 0.8 + 0.06) * (day + sun * 0.4), bubbles * 0.5);
    const float2 loose = lace(frame.noise, in.skin, cover, frame.time, pixel);
    const float2 trail = lace(frame.noise, in.skin * 1.7 + 11, saturate(max(wake.cover, rimFoam(water, in.at))), frame.time, pixel);
    const float slim = 1 / (1 + pow(in.traits.x / (water.clarity * 0.5), 2));
    // No lábio a água cai em cordões, uns brancos e outros limpos.
    const float falling = slim * smoothstep(0.25, 0.8, steep) * saturate(1.5 - pixel * 5);
    const float cords = falling > 0 ? bumps(float3(in.skin.x * 3.1, in.skin.y * 0.32, 21 + frame.time * 0.3)).x * 0.6 + bumps(float3(in.skin.x * 8.3, in.skin.y * 0.7, 30 + frame.time * 0.5)).x * 0.4 : 0.5;
    const float foam = max(max(loose.x, smoothstep(0.8, 1, cover)), trail.x) * lerp(1, smoothstep(0.2, 0.62, cords), falling * 0.75);
    // A espuma tem altura: fiapos nas beiradas, montinhos no meio.
    const float4 rough = bumps(float3(in.skin * 5, in.at.y * 5 + frame.time));
    const float4 grainy = bumps(float3(in.skin * 17, in.at.y * 17 + frame.time * 2));
    const float4 billow = bumps(float3(in.skin * 1.5, 3 + in.at.y + frame.time * 0.5));
    // Cada tamanho de montinho some quando fica menor que um ponto da tela.
    const float2 lumps = billow.yz * (0.3 * saturate(1.5 - pixel * 1.5)) + rough.yz * (0.3 * saturate(1.5 - pixel * 5)) +
                         grainy.yz * (0.22 * saturate(1.5 - pixel * 17));
    // De perto ela é feita de grumos rasgados, puxados pela queda: o lado do sol acende e os sulcos têm a cor da água.
    const float close = foam * saturate(1.5 - pixel * 60);
    float pits = 0;
    if (close > 0) {
        const float2 clot = in.skin * float2(8, 4.5) + (rough.yz) * 0.15;
        const float2 lit = float2(dot(across, frame.sunFrom.xyz), dot(down, frame.sunFrom.xyz)) + float2(0.15, -0.2);
        const float high = layers(frame.noise, float3(clot, frame.time * 0.4));
        const float beside = layers(frame.noise, float3(clot + lit * 0.22, frame.time * 0.4));
        pits = close * saturate(0.35 + (beside - high) * 2.6 + (0.5 - high) * 1.5);
    }
    const float3 puffy = normalize(normal - (across * lumps.x + down * lumps.y));
    const float wrap = saturate(dot(puffy, frame.sunFrom.xyz) * 0.75 + 0.25);
    const float tall = saturate((billow.x - 0.5) * 0.7 + rough.x * 0.55 + grainy.x * 0.25 + max(loose.y, trail.y) * 0.45 - 0.05 + (cords - 0.5) * 1.6 * falling);
    // Na sombra ela não fica cinza: a luz que passa pela água e a do céu a deixam azulada e clara.
    // No teto do tubo, o sol vem de trás e a acende.
    const float3 leaked = (water.shallow * (0.22 + 0.2 * slim) + 0.03 + 0.08 * slim) * frame.sunLight.xyz * (1 - sunlit);
    const float3 white = 0.94 * ((day * (0.62 + 0.5 * puffy.y) + leaked) * lerp(0.62, 1.08, tall) + sun * (wrap * lerp(0.75, 1, tall))) * lerp(float3(1), 0.35 + 0.4 * water.shallow, pits);
    color = lerp(color, white, foam * lerp(0.8, 0.98, tall) * lerp(1, 0.72, slim * (1 - sunlit)));
    // O antisserrilhado segue o que mais aparece aqui: o fundo ou a superfície.
    const float clear = deep.clear * (1 - mirror) * (1 - foam);
    if (clear > 0.35) motion = deep.motion;

    // Ao longe o mar se mistura ao horizonte.
    return { float4(lerp(color, frame.dome != 0 ? frame.backdrop.xyz : color, 1 - exp(-pow(far / 900, 2))), lerp(0.25, 0.7, clear)), motion };
}

[shader("fragment")]
Painted waterFragment(Varying in) {
    if (inTheWay(in) > 0) discard;
    return waterSeen(in);
}

// O pedaço que se desfaz tem várias camadas: a cortina, o avesso dela, o teto do tubo. Primeiro se acha a mais perto.
[shader("fragment")]
void waterNearestFragment(Varying in) {
    const float gone = inTheWay(in);
    if (gone <= 0 || gone >= 1) discard;
    if (in.position.z < textures[push.depth].Load(int3(int2(in.position.xy), 0)).r) discard;
}

// E elas se desenham de trás para a frente, por cima do resto da água já pronta.
[shader("fragment")]
float4 waterFadingFragment(Varying in) : SV_Target {
    const float gone = inTheWay(in);
    if (gone <= 0 || gone >= 1) discard;
    const bool first = in.position.z >= textures[push.nearest].Load(int3(int2(in.position.xy), 0)).r;
    const uint part = first ? 2 : (dot(in.normal, push.frame.eye.xyz - in.at) > 0 ? 1 : 0);
    if (part != push.part) discard;
    return float4(waterSeen(in).light.rgb * (1 - gone), 1 - gone);
}

// --- O borrifo: cada gota é uma conta a partir do número dela e do tempo, sem memória ---

struct Drop {
    float4 position : SV_Position;
    float2 corner;
    nointerpolation float3 light;
    nointerpolation float strength;
    nointerpolation float mist;
    float ahead;
    nointerpolation float size;
};

[shader("vertex")]
Drop sprayVertex(uint vertex : SV_VulkanVertexID, uint wave : SV_VulkanInstanceID) {
    static const float2 corners[6] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
    const Drop none = { float4(2, 2, 2, 1), 0, 0, 0, 0, 0, 0 };
    Frame* frame = push.frame;
    Water* water = frame.water + wave;
    const int id = int(vertex / 6 + wave * 90001);
    const float2 r = dice2(int3(id, 1, 1));
    const bool mist = r.x < 0.3;
    const float life = mist ? lerp(1.1, 2, r.y) : lerp(0.5, 1.15, r.y);
    const float turn = frame.time / life + dice(int3(id, 2, 0));
    const int cycle = int(floor(turn));
    const float lived = (turn - floor(turn)) * life;
    const float2 a = dice2(int3(id, cycle, 3)), b = dice2(int3(id, cycle, 4)), c = dice2(int3(id, cycle, 5));

    // Nasce em algum ponto da parte que quebra, onde ela estava naquele momento.
    const float age = lerp(2.4, 8.5, pow(a.x, 1.3));
    const float before = water.age - water.aging * lived;
    if (water.peel <= 0) return none;
    float x = water.at.x + (before - age) / water.peel;
    // Na quebra irregular, o lugar dessa idade fica um pouco antes ou depois.
    for (uint i = 0; i < 3 && water.ragged != 0; ++i) x += clamp((ageAt(water, x).x - water.age + before - age) / water.peel, -4, 4);
    const float u = a.y * float(water.points - 1);
    const Section s = section(water, u, age);
    // Antes de o lábio cair, só algumas gotas se soltam dele.
    const float kept = lerp(0.22, 1, smoothstep(4.4, 5.4, age));
    if (dice(int3(id, cycle, 6)) > kept || s.value.z < 0.25 + 0.7 * b.x || abs(x - water.center) > 45) return none;
    const float3 born = float3(x, water.at.y + s.value.y, water.at.z - water.travel * lived + s.value.x);
    const float3 out3 = normalize(float3(0.25, s.byU.x, -s.byU.y));
    const float late = (age - 5.6) / 0.9;
    const float burst = exp(-late * late);
    const float3 speed = float3((b.y - 0.5) * 2.2, 1.2 + burst * lerp(1, 8, c.x * c.x), water.travel * 0.75 - c.y * 1.6) +
                         out3 * (0.7 + burst * 1.8 * c.y);
    const float fall = mist ? 1.6 : 9.81;
    const float drag = mist ? 1.3 : 0.25;
    const float went = (1 - exp(-drag * lived)) / drag;
    float3 at = water.toWorld(born + speed * went - float3(0, fall * lived * lived * 0.5, 0));
    at.y += swellAt(frame, water, at.xz).x;

    const float part = lived / life;
    const float size = mist ? lerp(0.35, 1.5, part) * lerp(0.6, 1.4, c.x) : lerp(0.01, 0.038, pow(c.y, 3)) * (1 - part * 0.4);
    const float2 corner = corners[vertex % 6];
    float4 position = push.frame.onScreen(at);
    if (position.w < 0.4) return none;
    const float3 right = normalize(frame.right.xyz), up = normalize(frame.up.xyz);
    position = push.frame.onScreen(at + (right * corner.x + up * corner.y) * size);
    const float3 light = frame.skyLight.xyz + frame.sunLight.xyz * max(0.55 * lit(water.shadow, water.sun, at, 0), water.shallow * 0.3 + 0.02) +
                         fromLamps(frame, position, at, 0, 1);
    // Perto demais da câmera uma gota taparia a tela.
    const float clear = saturate((position.w - 2) / 5);
    const float fade = clear * (mist ? 0.26 * smoothstep(0, 0.15, part) * (1 - part) : 0.9 * (1 - part * part));
    return { position, corner, light * 0.9, fade, mist ? 1.0 + float(id % 97) : 0, position.w, size };
}

[shader("fragment")]
float4 sprayFragment(Drop in) : SV_Target {
    if (push.frame.shapes != 0) discard;
    const float d = length(in.corner);
    if (d > 1) discard;
    float cover = 1 - smoothstep(0.55, 1, d);
    if (in.mist > 0) cover = pow(1 - d, 1.4) * smoothstep(0.25, 0.75, layers(push.frame.noise, float3(in.corner * 1.6 + in.mist, push.frame.time * 0.5)));
    // Onde encontra a água, some aos poucos, como se tivesse volume.
    const float behind = in.ahead - sceneAhead(push.frame, in.position.xy);
    cover *= in.strength * saturate((in.mist > 0 ? 0.6 : 1) - behind / max(in.size, 1e-3));
    return float4(in.light * cover, cover);  // já multiplicada pela cobertura
}
