// O mar e a onda: a malha varrida, a luz que a atravessa, a espuma e o borrifo.
#include "render/shaders/sea.slang"
#include "render/shaders/sky.slang"

struct Push {
    Frame* frame;
    uint light;  // a cena sem a água
    uint depth;
    uint motion;
};
[[vk::push_constant]] Push push;

// --- O corte, com as mesmas contas de estado/wave.cpp ---

struct Spline {
    int first;
    float4 value;
    float4 slope;
};

Spline spline(float at, uint count) {
    const float base = clamp(floor(at), 0, float(count - 1));
    const float t = saturate(at - base);
    const float s = 1 - t;
    Spline out;
    out.first = int(base) - 1;
    out.value = float4(s * s * s, 3 * t * t * t - 6 * t * t + 4, -3 * t * t * t + 3 * t * t + 3 * t + 1, t * t * t) / 6;
    out.slope = float4(-s * s, 3 * t * t - 4 * t, -3 * t * t + 2 * t + 1, t * t) / 2;
    return out;
}

struct Section {
    float3 value;  // distância, altura, espuma
    float2 byU;
    float2 byAge;
};

Section section(Water* water, float u, float age) {
    const float last = float(water.points - 1);
    const float within = clamp(u, 0, last);
    const Spline along = spline(within, water.points);
    const Spline aging = spline(clamp(age, 0, float(water.ages - 1)), water.ages);
    Section out = {};
    for (int j = 0; j < 4; ++j) {
        const uint row = uint(clamp(aging.first + j, 0, int(water.ages) - 1)) * water.points;
        for (int i = 0; i < 4; ++i) {
            const float3 p = water.net[row + uint(clamp(along.first + i, 0, int(water.points) - 1))].xyz;
            out.value += p * (along.value[i] * aging.value[j]);
            out.byU += p.xy * (along.slope[i] * aging.value[j]);
            out.byAge += p.xy * (along.value[i] * aging.slope[j]);
        }
    }
    if (u != within) {
        out.value.x += u - within;
        out.byU = float2(1, 0);
    }
    if (age <= 0 || age >= float(water.ages - 1)) out.byAge = 0;
    return out;
}

// Espessura da parede, quanto do céu aparece e o comprimento da água até ali.
float3 traits(Water* water, float u, float age) {
    const float2 last = float2(water.traitPoints - 1, water.traitAges - 1);
    const float2 at = clamp(float2(u / float(water.points - 1), age / float(water.ages - 1)), 0, 1) * last;
    const uint2 low = min(uint2(at), uint2(last) - 1);
    const float2 part = at - float2(low);
    const uint corner = low.y * water.traitPoints + low.x;
    return lerp(lerp(water.traits[corner].xyz, water.traits[corner + 1].xyz, part.x),
                lerp(water.traits[corner + water.traitPoints].xyz, water.traits[corner + water.traitPoints + 1].xyz,
                     part.x), part.y);
}

struct Surface {
    float3 at;
    float3 normal;
    float3 traits;
    float foam;
    float2 skin;  // coordenadas presas à água: quando a onda passa, a espuma sobe pela parede
};

// A água empolada: só aparência, as regras não a veem.
float4 lumps(float3 p, float time) {
    const float4 big = bumps(p * 1.3 + float3(0, -time * 0.9, 0));
    const float4 small = bumps(p * 3.4 + float3(4, -time * 1.6, 0));
    return float4(big.x - 0.35 + small.x * 0.35, big.yzw * 1.3 + small.yzw * 1.19);
}

Surface surface(Frame* frame, float u, float x) {
    Water* water = frame.water;
    const float age = water.age - water.peel * (x - water.at.x);
    const Section s = section(water, u, age);
    Surface out;
    out.at = water.at + float3(x - water.at.x, s.value.y, s.value.x);
    const float2 along = -water.peel * s.byAge.yx;
    out.normal = normalize(float3(s.byU.y * along.y - s.byU.x * along.x, s.byU.x, -s.byU.y));
    out.foam = s.value.z;
    out.traits = traits(water, u, age);
    const float beyond = u - clamp(u, 0, float(water.points - 1));
    out.skin = float2(x, out.traits.z + beyond + water.at.z);
    // Outras ondulações vêm atrás, mar adentro.
    const float open = saturate(-beyond / 25);
    if (open > 0) {
        const float phase = out.at.z * 0.16 - frame.time * 0.5 + bumps(float3(x * 0.012, out.at.z * 0.01, 5)).x * 5;
        out.at.y += open * 0.5 * (sin(phase) + 0.3 * sin(phase * 1.9 + x * 0.02));
        out.normal = normalize(out.normal - float3(0, 0, open * 0.08 * cos(phase)));
    }
    const float rough = smoothstep(0.45, 1, out.foam);
    if (rough > 0) {
        const float3 p = float3(out.skin.x, out.at.y, out.skin.y);
        const float4 l = lumps(p, frame.time);
        out.at += out.normal * (l.x * rough * 0.42);
        const float3 slope = l.yzw * (rough * 0.42);
        out.normal = normalize(out.normal - (slope - out.normal * dot(slope, out.normal)));
    }
    return out;
}

float2 gridAt(Water* water, uint vertex) {
    return float2(water.us[vertex / water.columns], water.center + water.xs[vertex % water.columns]);
}

// Onde estava, no quadro anterior, a água que hoje está em (u, x). A malha acompanha a onda e a água não:
// procura o u que tinha o mesmo comprimento.
float3 surfaceBefore(Frame* past, Surface now, float u, float x) {
    Water* water = past.water;
    const Surface same = surface(past, u, x);
    const Section s = section(water, u, water.age - water.peel * (x - water.at.x));
    const float shift = (now.skin.y - same.skin.y) / max(length(s.byU), 0.05);
    return surface(past, u + clamp(shift, -1, 1), x).at;
}

// --- A água vista pelo sol ---

[shader("vertex")]
float4 waterShadowVertex(uint vertex : SV_VulkanVertexID) : SV_Position {
    Water* water = push.frame.water;
    const float2 grid = gridAt(water, vertex);
    return water.sun.matrix.apply(surface(push.frame, grid.x, grid.y).at);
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
Varying waterVertex(uint vertex : SV_VulkanVertexID) {
    const float2 grid = gridAt(push.frame.water, vertex);
    const Surface s = surface(push.frame, grid.x, grid.y);
    Frame* past = push.frame.past;
    const float3 before = past.sea != 0 ? surfaceBefore(past, s, grid.x, grid.y) : s.at;
    return { push.frame.onScreen(s.at), s.at, s.normal, s.traits, s.skin, s.foam, push.frame.clip.apply(s.at),
             past.clip.apply(before) };
}

// A inclinação das ondinhas. As menores que um ponto da tela somem, para não chiar.
float2 ripples(float2 p, float time, float pixel, float calm) {
    float2 slope = 0;
    float size = 0.32;
    float strength = 0.17;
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

// Quanto de espuma há em um ponto, de 0 a 1. cover 1 é tudo branco; no meio, uma renda de fios.
float lace(float2 p, float cover, float time, float pixel) {
    if (cover <= 0.01) return 0;
    const float2 bend = float2(layers(float3(p * 0.5, time * 0.07)), layers(float3(p.yx * 0.5 + 8, time * 0.07))) - 0.5;
    const float2 q = p + bend * 2.6;
    const float2 wide = cells(q * float2(1.05, 0.7), time * 0.35);
    const float2 thin = cells(q * float2(3.4, 2.4) + 5, time * 0.5);
    const float web = max(1 - (wide.y - wide.x) * 1.9, (1 - (thin.y - thin.x) * 1.7) * 0.8);
    const float patches = layers(float3(p * 0.42, 4.4 + time * 0.03));
    const float torn = layers(float3(p * 1.7, 1.2 + time * 0.1));
    // De perto se veem as bolhas; de longe elas são menores que um ponto e só sobra a média.
    const float near = saturate(1 - pixel * 26);
    const float2 fizz = cells(p * 23, time);
    const float level = web * 0.42 + smoothstep(0.3, 0.72, patches) * 0.42 + (torn - 0.5) * 0.75 + 0.1 +
                        (0.34 - fizz.x) * 0.26 * near;
    const float soft = 0.07 + saturate(pixel * 1.5) * 0.3;
    const float edge = lerp(1.06, 0.02, pow(cover, 0.75));
    return smoothstep(edge - soft, edge + soft, level);
}

struct Trace {
    float cover;   // espuma
    float2 slope;  // quanto o sulco inclina a superfície
    float2 place;  // coordenadas do próprio rastro, para a espuma dele andar com ele
};

// O rastro em um ponto da água.
Trace wakeAt(Water* water, float2 p) {
    Trace none = {};
    if (any(p < water.wakeArea.xy) || any(p > water.wakeArea.zw)) return none;
    float side = 0;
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
        const float core = exp(-d * d * 2.2) * exp(-time * 0.35);
        const float arm = (d - 1) * 4;
        const float arms = exp(-arm * arm) * 0.75;
        const float here = fade * max(core, arms);
        if (here > cover) {
            cover = here;
            side = path.x * away.y > path.y * away.x ? far : -far;
        }
        const float groove = fade * exp(-time * 0.6) * exp(-d * d) * d;
        if (groove > deepest) {
            deepest = groove;
            slope = away / max(far, 1e-4) * (groove * 0.9);
        }
    }
    return { cover, slope, float2(p.x, side) };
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

Inside inside(Varying in, float3 normal, float3 toEye, float3 sunHere, float2 uv) {
    Frame* frame = push.frame;
    Water* water = frame.water;
    // A refração desloca o que se vê; se o deslocamento pega algo na frente da água, volta ao ponto certo.
    const float2 shift = (normal.xz - in.normal.xz) * 0.09 + in.normal.xz * 0.02;
    float2 at = clamp(uv + shift, 0.001, 0.999);
    float depth = textures[push.depth].SampleLevel(crisp, at, 0).r;
    if (depth > in.position.z) {
        at = uv;
        depth = textures[push.depth].SampleLevel(crisp, at, 0).r;
    }
    const float3 floor = frame.place(float2(at.x * 2 - 1, 1 - at.y * 2), depth);
    // A luz dobra ao entrar: na parede ela segue para dentro da onda; no plano, quase direto ao fundo.
    const float3 bent = refract(-toEye, normalize(in.normal), 0.75);
    float under = in.at.y - water.at.y + water.seabed;
    if (depth > 0) under = min(under, max(in.at.y - floor.y, 0));
    // O fundo não é liso: há manchas mais fundas e mais rasas.
    const float patches = layers(float3(in.at.xz * 0.028, 2.2));
    const float path = min(under / max(-bent.y, 0.06), 90) * lerp(1, 0.62 + 0.85 * smoothstep(0.38, 0.66, patches), saturate(under * 0.4));
    const float3 bottom = textures[push.light].SampleLevel(smooth, at, 0).rgb;
    const float3 through = clearance(water, path);

    // Onde a parede é fina o sol a atravessa e ela acende.
    const float thin = 1 / (1 + pow(in.traits.x / (water.clarity * 0.6), 2));
    const float haze = 1 - exp(-path / (water.clarity * 1.6));
    const float deep = 1 - exp(-pow(path / (water.clarity * 2.7), 1.6));
    const float3 own = lerp(water.shallow, water.deep, saturate(deep * (1 - thin * 0.85)));
    const float against = saturate(dot(-toEye, frame.sunFrom.xyz) * 0.5 + 0.5);
    const float open = in.traits.y;
    const float3 fill = frame.skyLight.xyz * lerp(0.4, 0.9, open) + frame.sunLight.xyz * 0.05 + sunHere * 0.21;
    const float3 glow = water.shallow * frame.sunLight.xyz * (thin * (0.16 + 0.5 * against * against));
    const float3 shown = bottom * through * (1 - haze);
    const float3 color = shown + own * fill * haze + glow * haze;
    const float3 weight = float3(0.2126, 0.7152, 0.0722);
    const float clear = depth > 0 ? dot(shown, weight) / max(dot(color, weight), 1e-4) : 0;
    return { color, clear, textures[push.motion].SampleLevel(crisp, at, 0).xy };
}

[shader("fragment")]
Painted waterFragment(Varying in) {
    Frame* frame = push.frame;
    float2 motion = moved(in.now, in.then);
    Water* water = frame.water;
    const float3 toEye = frame.eye.w > 0 ? normalize(frame.eye.xyz - in.at) : -normalize(frame.forward.xyz);
    float3 normal = normalize(in.normal);
    if (dot(normal, toEye) < 0) normal = normalize(normal - toEye * (dot(normal, toEye) * 1.02));
    const float sunlit = lit(water.shadow, water.sun, in.at, normal);
    const float3 sun = frame.sunLight.xyz * sunlit;
    if (frame.shapes != 0) {
        const float3 light = lerp(frame.groundLight.xyz, frame.skyLight.xyz, normal.y * 0.5 + 0.5) * (0.4 + 0.6 * in.traits.y);
        return { float4((light + sun * saturate(dot(normal, frame.sunFrom.xyz))) * 0.5, 0), motion };
    }
    const float2 dx = ddx(in.skin), dy = ddy(in.skin);
    const float pixel = max(length(dx), length(dy));
    const float far = length(frame.eye.xyz - in.at);

    // As ondinhas inclinam a superfície nos dois sentidos dela.
    // Na parede elas se esticam para cima, puxadas pela onda.
    const float steep = saturate(1 - normal.y);
    const Trace wake = wakeAt(water, in.skin);
    const float2 slope = wake.slope + ripples(in.skin * float2(1 + steep * 0.5, 1 - steep * 0.55), frame.time, pixel, 1) *
                         float2(1, 1 - steep * 0.6);
    const float3 across = normalize(float3(1, 0, 0) - normal * normal.x);
    const float3 down = cross(across, normal);
    const float3 waved = normalize(normal - (across * slope.x + down * slope.y));

    const float2 uv = in.position.xy / sizeOf(push.light);
    const Inside deep = inside(in, waved, toEye, sun, uv);
    float3 color = deep.color;

    // Reflexo do céu e do sol. Dentro do tubo o céu quase não aparece.
    float3 bounce = reflect(-toEye, waved);
    bounce.y = abs(bounce.y);
    const float mirror = schlick(dot(waved, toEye));
    const float3 seen = lerp(water.shallow * frame.skyLight.xyz * 0.8, skyMirrored(frame, bounce), saturate(in.traits.y * 1.25));
    color = lerp(color, seen, mirror * 0.9);
    const float spark = saturate(dot(bounce, frame.sunFrom.xyz));
    const float wide = saturate(pixel * 6);
    color += sun * (pow(spark, lerp(900, 120, wide)) * lerp(40, 4, wide) + pow(spark, 40) * 0.12);

    // Bolhas logo abaixo clareiam a água; a espuma por cima a cobre.
    const float cover = saturate(in.foam);
    const float bubbles = lace(in.skin * 0.8 + slope * 0.5 + 1.7, cover * 0.95, frame.time * 0.8, pixel + 0.35);
    const float3 day = frame.skyLight.xyz * lerp(0.55, 1, in.traits.y) + frame.groundLight.xyz * 0.4;
    color = lerp(color, (water.shallow * 0.8 + 0.06) * (day + sun * 0.4), bubbles * 0.5);
    const float solid = smoothstep(0.8, 1, cover);
    const float trail = lace(wake.place * 1.3, wake.cover, frame.time, pixel);
    const float foam = max(max(lace(in.skin, cover, frame.time, pixel), solid), trail);
    const float4 rough = bumps(float3(in.skin * 5, in.at.y * 5 + frame.time));
    const float4 grainy = bumps(float3(in.skin * 17, in.at.y * 17 + frame.time * 2));
    const float3 bumpy = rough.yzw + grainy.yzw * 0.7;
    const float3 puffy = normalize(normal + (bumpy - normal * dot(bumpy, normal)) * (-0.2 * saturate(1 - pixel * 5)));
    const float wrap = saturate(dot(puffy, frame.sunFrom.xyz) * 0.75 + 0.25);
    // Na sombra a espuma não fica cinza: a luz que passa pela água a deixa azulada.
    const float3 leaked = water.shallow * frame.sunLight.xyz * 0.16 * (1 - sunlit);
    const float3 white = 0.92 * (day * (0.6 + 0.35 * rough.x + 0.2 * grainy.x) + sun * wrap + leaked);
    color = lerp(color, white, foam * 0.96);
    // O antisserrilhado segue o que mais aparece aqui: o fundo ou a superfície.
    const float clear = deep.clear * (1 - mirror) * (1 - foam);
    if (clear > 0.35) motion = deep.motion;

    // Ao longe o mar se mistura ao horizonte.
    return { float4(lerp(color, frame.dome != 0 ? frame.backdrop.xyz : color, 1 - exp(-pow(far / 900, 2))), lerp(0.25, 0.7, clear)), motion };
}

// --- O borrifo: cada gota é uma conta a partir do número dela e do tempo, sem memória ---

struct Drop {
    float4 position : SV_Position;
    float2 corner;
    nointerpolation float3 light;
    nointerpolation float strength;
    nointerpolation float mist;
};

[shader("vertex")]
Drop sprayVertex(uint vertex : SV_VulkanVertexID) {
    static const float2 corners[6] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
    const Drop none = { float4(2, 2, 2, 1), 0, 0, 0, 0 };
    Frame* frame = push.frame;
    Water* water = frame.water;
    const int id = int(vertex / 6);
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
    const float x = water.at.x + (before - age) / water.peel;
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
    const float3 at = born + speed * went - float3(0, fall * lived * lived * 0.5, 0);

    const float part = lived / life;
    const float size = mist ? lerp(0.35, 1.5, part) * lerp(0.6, 1.4, c.x) : lerp(0.01, 0.038, pow(c.y, 3)) * (1 - part * 0.4);
    const float2 corner = corners[vertex % 6];
    float4 position = push.frame.onScreen(at);
    if (position.w < 0.4) return none;
    const float3 right = normalize(frame.right.xyz), up = normalize(frame.up.xyz);
    position = push.frame.onScreen(at + (right * corner.x + up * corner.y) * size);
    const float3 light = frame.skyLight.xyz + frame.sunLight.xyz * 0.55;
    // Perto demais da câmera uma gota taparia a tela.
    const float clear = saturate((position.w - 1.2) / 3);
    const float fade = clear * (mist ? 0.26 * smoothstep(0, 0.15, part) * (1 - part) : 0.9 * (1 - part * part));
    return { position, corner, light * 0.9, fade, mist ? 1.0 + float(id % 97) : 0 };
}

[shader("fragment")]
float4 sprayFragment(Drop in) : SV_Target {
    if (push.frame.shapes != 0) discard;
    const float d = length(in.corner);
    if (d > 1) discard;
    float cover = 1 - smoothstep(0.55, 1, d);
    if (in.mist > 0) cover = pow(1 - d, 1.4) * smoothstep(0.25, 0.75, layers(float3(in.corner * 1.6 + in.mist, push.frame.time * 0.5)));
    cover *= in.strength;
    return float4(in.light * cover, cover);  // já multiplicada pela cobertura
}
