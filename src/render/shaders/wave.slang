// A malha da onda: o corte varrido ao longo dela, com as mesmas contas de estado/wave.cpp.
#ifndef WAVE
#define WAVE
#include "render/shaders/sea.slang"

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
    out.value.xy *= water.size;
    out.byU *= water.size;
    out.byAge *= water.size;
    if (u != within) {
        out.value.x += u - within;
        out.byU = float2(1, 0);
    }
    if (age <= 0 || age >= float(water.ages - 1)) out.byAge = 0;
    return out;
}

// A idade da quebra em um lugar da crista e, em y, quanto ela muda por metro.
float2 ageAt(Water* water, float x) {
    // Comprimento, peso e fase de cada trecho da quebra irregular. Iguais em estado/wave.cpp.
    static const float3 stretches[3] = { { 0.13, 0.5, 1.3 }, { 0.31, 0.32, 4.1 }, { 0.73, 0.18, 2.6 } };
    float2 out = float2(water.age - water.peel * (x - water.at.x), -water.peel);
    for (uint i = 0; i < 3 && water.ragged != 0; ++i) {
        const float3 s = stretches[i];
        out += water.ragged * s.y * float2(sin(s.x * x + s.z), s.x * cos(s.x * x + s.z));
    }
    return out;
}

// Quanto as ondulações que cruzam o mar erguem a água em um lugar da cena e, em yz, a inclinação delas.
float3 swellAt(Frame* frame, Water* water, float2 p) {
    float3 sum = 0;
    for (uint i = 0; i < water.swellCount; ++i) {
        const float4 s = water.swells[i];
        const float turn = dot(s.xy, p) + s.z;
        // Ao longe a malha é mais larga que ela: some aos poucos, para não virar um quadriculado.
        const float crests = distance(p, frame.eye.xz) * length(s.xy) / 6.2831853;
        sum += float3(sin(turn), s.xy * cos(turn)) * (s.w * smoothstep(12, 5, crests));
    }
    return sum;
}

// Espessura da parede, quanto do céu aparece e o comprimento da água até ali.
float4 traits(Water* water, float u, float age) {
    const float2 last = float2(water.traitPoints - 1, water.traitAges - 1);
    const float2 at = clamp(float2(u / float(water.points - 1), age / float(water.ages - 1)), 0, 1) * last;
    const uint2 low = min(uint2(at), uint2(last) - 1);
    const float2 part = at - float2(low);
    const uint corner = low.y * water.traitPoints + low.x;
    const float4 found = lerp(lerp(water.traits[corner], water.traits[corner + 1], part.x),
                              lerp(water.traits[corner + water.traitPoints], water.traits[corner + water.traitPoints + 1],
                                   part.x), part.y);
    return found * float4(water.size, 1, water.size, 1);
}

struct WaveSkin {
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

// A distância de um ponto até a beira do que boia, vista de cima, em metros. Negativa, está embaixo dele.
float fromHull(Hull h, float2 p) {
    const float2 size = float2(h.halfLong, h.halfWide);
    const float2 q = p / size;
    const float k = length(q);
    return k < 1e-3 ? -h.halfWide : k * (k - 1) / length(q / size);
}

// A altura da água em volta do que boia: cede embaixo e se amontoa na beira. p e o que volta seguem os eixos dele.
float yielded(Hull h, float3 p) {
    const float out = fromHull(h, p.xz);
    if (out > 0.9 || abs(p.y) > 0.7) return p.y;
    // De perto ela não passa do fundo; dali para fora a parede do buraco sobe até a altura de antes.
    const float roof = -h.deep + max(out + 0.03, 0) * 0.9 + pow(max(out, 0), 2) * 2;
    const float over = p.y - roof;
    const float low = p.y - 0.5 * (over + sqrt(over * over + 0.0009));
    const float rim = (out - 0.17) / 0.1;
    return low + h.froth * 0.045 * exp(-rim * rim) * smoothstep(0.4, 0.15, abs(p.y));
}

void press(Water* water, inout float3 at, inout float3 normal) {
    for (uint i = 0; i < water.hullCount; ++i) {
        const Hull h = water.hulls[i];
        const float3 away = at - h.at;
        if (dot(away, away) > pow(h.halfLong + 1, 2)) continue;
        const float3 p = float3(dot(away, h.along), dot(away, h.up), dot(away, h.side));
        const float3 n = float3(dot(normal, h.along), dot(normal, h.up), dot(normal, h.side));
        if (n.y < 0.2) continue;
        // A superfície em volta do ponto é um plano: ele diz a altura ao lado, e a diferença é a nova inclinação.
        const float2 slope = -n.xz / n.y;
        const float step = 0.03;
        const float here = yielded(h, p);
        const float ahead = yielded(h, p + float3(step, slope.x * step, 0));
        const float beside = yielded(h, p + float3(0, slope.y * step, step));
        at += h.up * (here - p.y);
        const float3 bentTo = normalize(float3(here - ahead, step, here - beside));
        normal = normalize(h.along * bentTo.x + h.up * bentTo.y + h.side * bentTo.z);
    }
}

// A espuma na beira do que boia.
float rimFoam(Water* water, float3 at) {
    float most = 0;
    for (uint i = 0; i < water.hullCount; ++i) {
        const Hull h = water.hulls[i];
        const float3 away = at - h.at;
        if (abs(dot(away, h.up)) > 0.3) continue;
        const float2 p = float2(dot(away, h.along), dot(away, h.side));
        const float out = fromHull(h, p);
        // Na proa a água ainda está limpa; ela espuma da metade para trás.
        const float back = smoothstep(0.75, -0.5, p.x / h.halfLong);
        const float wide = 0.05 + 0.16 * back;
        most = max(most, h.froth * lerp(0.45, 1, back) * exp(-pow(max(out, 0) / wide, 2)));
    }
    return most;
}

// Quanto cada pedaço da borda desceu além dos vizinhos, em metros.
float fingers(float2 p) {
    const float wide = bumps(float3(p.x * 0.55, 3, p.y * 0.15)).x;
    const float thin = bumps(float3(p.x * 1.7, 9, p.y * 0.3)).x;
    const float hair = bumps(float3(p.x * 4.2, 15, p.y * 0.5)).x;
    return 0.4 * wide * wide + 0.38 * thin * thin * (0.3 + wide) + 0.13 * hair * hair;
}

// index diz qual das ondas: elas vêm da mais perto da praia à mais longe.
WaveSkin surface(Frame* frame, uint index, float u, float x) {
    Water* water = frame.water + index;
    const float2 aged = ageAt(water, x);
    const float age = aged.x;
    const Section s = section(water, u, age);
    WaveSkin out;
    out.at = water.at + float3(x - water.at.x, s.value.y, s.value.x);
    const float2 along = aged.y * s.byAge.yx;
    out.normal = normalize(float3(s.byU.y * along.y - s.byU.x * along.x, s.byU.x, -s.byU.y));
    out.foam = s.value.z;
    const float4 known = traits(water, u, age);
    out.traits = known.xyz;
    const float beyond = u - clamp(u, 0, float(water.points - 1));
    out.skin = float2(x, out.traits.z + beyond + water.at.z);
    // A água das ondas da frente é mais comprida que o chão embaixo dela: a de trás continua de onde ela acaba.
    for (uint i = 0; i < index; ++i) {
        Water* front = frame.water + i;
        const float then = ageAt(front, x).x;
        out.skin.y += traits(front, 0, then).z - section(front, 0, then).value.x;
    }
    // Outras ondulações vêm atrás, mar adentro. Elas se aquietam onde começa a onda seguinte.
    const float open = saturate(-beyond / 25) * saturate((out.at.z - water.low) / 25) * smoothstep(340, 140, distance(water.toWorld(out.at), frame.eye.xyz));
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
    // A borda do lábio não é uma régua: onde a água já espuma, ela se desfia em dedos que caem à frente.
    // Como a espuma, é só aparência: onde a água é lisa, ela fica onde as regras a veem.
    const float loose = known.w * smoothstep(0, 0.3, out.foam);
    if (loose > 0) {
        const float3 falls = float3(0, -1, 0.35) * loose;
        const float here = fingers(float2(x, frame.time));
        out.at += falls * here;
        out.normal = normalize(out.normal - float3(dot(falls, out.normal) * (fingers(float2(x + 0.05, frame.time)) - here) / 0.05, 0, 0));
    }
    // Dali para a frente, ou para trás, o mar é de outra onda.
    const float within = clamp(out.at.z, water.low, water.high);
    if (within != out.at.z) {
        out.skin.y += within - out.at.z;
        out.at = float3(x, water.at.y, within);
        out.normal = float3(0, 1, 0);
        out.foam = 0;
    }
    out.at = water.toWorld(out.at);
    out.normal = water.toWorld(out.normal);
    if (water.swellCount > 0) {
        const float3 rise = swellAt(frame, water, out.at.xz);
        out.at.y += rise.x;
        out.normal = normalize(out.normal - float3(rise.y, 0, rise.z) * out.normal.y);
    }
    press(water, out.at, out.normal);
    return out;
}

float2 gridAt(Water* water, uint vertex) {
    return float2(water.us[vertex / water.columns], water.center + water.xs[vertex % water.columns]);
}

// Onde estava, no quadro anterior, a água que hoje está em (u, x). A malha acompanha a onda e a água não:
// procura o u que tinha o mesmo comprimento.
float3 surfaceBefore(Frame* past, uint index, WaveSkin now, float u, float x) {
    Water* water = past.water + index;
    const WaveSkin same = surface(past, index, u, x);
    const Section s = section(water, u, ageAt(water, x).x);
    const float shift = (now.skin.y - same.skin.y) / max(length(s.byU), 0.05);
    return surface(past, index, u + clamp(shift, -1, 1), x).at;
}

#endif
