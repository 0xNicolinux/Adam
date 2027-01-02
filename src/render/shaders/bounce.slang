// A luz rebatida: divide a cena em blocos, ilumina cada um e junta, em cada ponto da tela, o que chega deles.
#include "render/shaders/custom.slang"
#include "render/shaders/grid.slang"
#include "render/shaders/ground.slang"
#include "render/shaders/light.slang"
#include "render/shaders/ponds.slang"

// --- A cena vira blocos ---

struct BlockPush {
    Frame* frame;
    Instance* instances;
    Vertex* vertices;
    uint* order;
    Bone* bones;
    Hold* holds;
    uint* indices;
    uint* blocks;  // quatro números por face de cada bloco (Sums)
    uint level;
};

struct Varying {
    float4 position : SV_Position;
    float3 at;
    float3 normal;
    float2 uv;
    nointerpolation uint instance;
#ifdef GAME_SURFACE
    float3 local;
#endif
};

// A imagem dos blocos em quadradinhos de 8 por 8, e quais têm algo, anotados depois das somas.
static const uint patchSide = 8;
static const uint patchesAt = gridSide * gridSide * gridSide * 24;
uint patchOf(uint3 cell, uint face) {
    const uint across = gridSide / patchSide;
    return patchesAt + ((cell.z * across + cell.y / patchSide) * across + cell.x / patchSide) * 6 + face;
}

// Os quatro números de uma face: duas somas em cada um, e a contagem. Cabem mil pontos, e uma face inteira tem quatro.
struct Sums {
    float3 albedo;
    float glow;
    float3 place;  // onde a superfície passa dentro do bloco, em média, de 0 a 1
};
Sums sumsAt(uint* sums) {
    const float count = float(sums[3] & 0xffff);
    const float3 color = float3(sums[0] & 0xffff, sums[0] >> 16, sums[1] & 0xffff) / (63 * count);
    return { color * color, float(sums[1] >> 16) / (4 * count), float3(sums[2] & 0xffff, sums[2] >> 16, sums[3] >> 16) / (63 * count) };
}

// Cada triângulo é visto do eixo para o qual mais aponta: assim ele nunca some por estar de lado.
[shader("vertex")]
Varying blockVertex(uint vertex : SV_VulkanVertexID, uint instance : SV_VulkanInstanceID, uniform BlockPush push) {
    const uint which = push.order[instance];
    const Instance i = push.instances[which];
    float3 corners[3];
    float3 normal = 0;
    float2 uv = 0;
    float3 local = 0;
    for (uint c = 0; c < 3; ++c) {
        const uint index = push.indices[vertex - vertex % 3 + c];
        const Vertex v = push.vertices[index];
        const Bone bone = boneAt(push.bones, push.holds, i.bones, index);
        corners[c] = i.place(bent(bone, v.at, 1));
        float3 facing = i.turn(bent(bone, v.normal, 0));
#ifdef GAME_BEND
        game::bend(corners[c], facing, spotOf(i, corners[c], v.at, normalize(facing), float2(v.u, v.v), push.frame.time, push.frame.noise));
#endif
        corners[c] = push.frame.rounded(corners[c]);
        if (c != vertex % 3) continue;
        normal = facing;
        uv = float2(v.u, v.v);
        local = v.at;
    }
    const float3 at = corners[vertex % 3];
    const float3 facing = abs(cross(corners[1] - corners[0], corners[2] - corners[0]));
    const float3 p = (at - push.frame.grid.corners[push.level]) / (push.frame.grid.cells[push.level] * float(gridSide)) * 2 - 1;
    const float2 seen = facing.x > facing.y && facing.x > facing.z ? p.zy : (facing.y > facing.z ? p.xz : p.xy);
#ifdef GAME_SURFACE
    return { float4(seen, 0.5, 1), at, normal, uv, which, local };
#else
    return { float4(seen, 0.5, 1), at, normal, uv, which };
#endif
}

[shader("fragment")]
void blockFragment(Varying in, uniform BlockPush push) {
    const Instance i = push.instances[in.instance];
    float3 normal = direction(in.normal, float3(0, 1, 0));
    // Uma superfície bem na divisa de dois blocos fica no de trás dela.
    const float3 p = (in.at - push.frame.grid.corners[push.level]) / push.frame.grid.cells[push.level] - normal * 0.02;
    const uint ground = i.kind >> 8;
    const float3 there = push.frame.unrounded(in.at);
    float3 albedo;
    if (ground != 0) {
        const Surface own = groundAt(push.frame.grounds + (ground - 1), push.frame.noise, there, normal, there.y - i.rows[1].w, in.uv, 1000);
        albedo = own.albedo * i.tint.rgb;
    } else {
        Texture2D image = textures[NonUniformResourceIndex(i.image)];
        const float4 tiles = image.Sample(tiled, in.uv), once = image.Sample(smooth, in.uv);
        const float4 texel = i.repeats() ? tiles : once;
        if (texel.a < cutout) discard;
        albedo = toLight(texel.rgb) * i.tint.rgb;
    }
    float shine = i.tint.w;
#ifdef GAME_SURFACE
    Paint paint = { albedo, normal, max(i.gloss, 0), max(i.metal, 0), 0, 1 };
    Spot spot = spotOf(i, there, in.local, normal, in.uv, push.frame.time, push.frame.noise);
    if (i.extra != 0) spot.extra = textures[NonUniformResourceIndex(i.extra)].Sample(smooth, in.uv);
    game::surface(paint, spot);
    if (paint.cover < cutout) discard;
    albedo = paint.color;
    // Só cabe a força da luz própria, na cor da superfície: quanto mais forte, mais a cor é a dela.
    const float own = max(paint.glow.r, max(paint.glow.g, paint.glow.b));
    if (own > 0) {
        shine += own;
        albedo = lerp(albedo, paint.glow / own, own / (own + 1));
    }
#endif
    if (any(p < 0) || any(p >= float(gridSide))) discard;
    const uint3 cell = uint3(p);
    const uint block = ((cell.z * gridSide + cell.y) * gridSide + cell.x) * 24;
    const uint3 color = uint3(sqrt(saturate(albedo)) * 63 + 0.5);
    const uint glow = uint(clamp(shine * 4, 0, 63) + 0.5);
    const uint3 place = uint3(frac(p) * 63 + 0.5);
    for (uint axis = 0; axis < 3; ++axis) {
        if (abs(normal[axis]) < 0.35) continue;
        const uint back = normal[axis] > 0 ? 0 : 1;
        for (uint side = 0; side < 2; ++side) {
            // Um plano é visto dos dois lados.
            if (side != back && (i.kind & 2) == 0) continue;
            uint* sums = push.blocks + (block + (axis * 2 + side) * 4);
            InterlockedAdd(sums[0], color.r | (color.g << 16));
            InterlockedAdd(sums[1], color.b | (glow << 16));
            InterlockedAdd(sums[2], place.x | (place.y << 16));
            InterlockedAdd(sums[3], 1 | (place.z << 16));
            push.blocks[patchOf(cell, axis * 2 + side)] = 1;
        }
    }
}

// --- Cada bloco recebe luz ---

struct Screen {
    float4 position : SV_Position;
    float2 uv;
};

[shader("vertex")]
Screen bounceVertex(uint vertex : SV_VulkanVertexID) {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return { float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1), uv };
}

struct LightPush {
    Frame* frame;
    uint* blocks;
    uint level;
    uint quarter;  // que parte dos blocos recebe luz neste quadro, de 0 a 3; 4 = todos
};

// Um quadradinho por instância. Quase todos estão vazios e somem aqui, sem gastar um ponto.
[shader("vertex")]
Screen lightVertex(uint vertex : SV_VulkanVertexID, uint instance : SV_VulkanInstanceID, uniform LightPush push) {
    const uint side = gridSide * gridTiles;
    const uint2 count = uint2(side * 6, side) / patchSide;
    const uint2 patch = uint2(instance % count.x, instance / count.x), first = patch * patchSide;
    const uint2 tile = (first % side) / gridSide;
    if (push.blocks[patchOf(uint3(first % gridSide, tile.y * gridTiles + tile.x), first.x / side)] == 0) return { float4(0, 0, 0, 1), 0 };
    static const uint2 corners[6] = { uint2(0, 0), uint2(1, 0), uint2(1, 1), uint2(0, 0), uint2(1, 1), uint2(0, 1) };
    const float2 uv = float2(patch + corners[vertex]) / float2(count);
    return { float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1), uv };
}

// A soma de todas as lâmpadas, sem a divisão da vista: um bloco pode estar fora dela.
float3 allLamps(Frame* frame, float3 at, float3 normal) {
    float3 sum = 0;
    for (uint i = 0; i < frame.lampCount; ++i) {
        const Lamp lamp = frame.lamps[i];
        if (distance(lamp.at, at) < lamp.reach) sum += fromLamp(frame, lamp, at, normal, 0);
    }
    return sum;
}

uint countAt(LightPush push, int3 cell, uint face) {
    return push.blocks[(((cell.z * gridSide + cell.y) * gridSide + cell.x) * 6 + face) * 4 + 3] & 0xffff;
}

// Uma face escondida: encostada em outra, ou dentro de algo sólido, e então a primeira à frente dela está de costas.
bool buried(LightPush push, int3 cell, uint face) {
    int3 step = 0;
    step[face / 2] = (face & 1) == 0 ? 1 : -1;
    if (all(cell + step >= 0) && all(cell + step < int(gridSide)) && countAt(push, cell + step, face ^ 1) > 0) return true;
    for (int3 at = cell + step; all(at >= 0) && all(at < int(gridSide)); at += step) {
        if (countAt(push, at, face ^ 1) > 0) return false;
        if (countAt(push, at, face) > 0) return true;
    }
    return false;
}

// Um bloco grande feito dos oito menores que cabem nele, como estavam no quadro anterior. Calculado no meio dele,
// veria o sol de fora da casa quando a parede é mais fina que o bloco. Devolve falso onde não há menores.
bool fromSmaller(Frame* frame, uint level, uint face, float3 cell, out float4 light) {
    light = 0;
    Grid* past = frame.past.grid;
    const float3 at = frame.grid.corners[level] + (cell + 0.5) * frame.grid.cells[level];
    const float3 p = (at - past.corners[level - 1]) / past.cells[level - 1];
    if (any(p < 1) || any(p > float(gridSide) - 1)) return false;
    const uint axis = face / 2;
    for (uint i = 0; i < 4; ++i) {
        float3 off = 0;
        off[(axis + 1) % 3] = (i & 1) != 0 ? 0.5 : -0.5;
        off[(axis + 2) % 3] = (i & 2) != 0 ? 0.5 : -0.5;
        off[axis] = (face & 1) == 0 ? 0.5 : -0.5;
        const float3 front = p + off;
        off[axis] = -off[axis];
        const float3 back = p + off;
        const uint atlas = frame.grid.before;
        const float4 near = textures[atlas].SampleLevel(crisp, inGrid(level - 1, face, front.xy, uint(front.z)), 0);
        const float4 far = textures[atlas].SampleLevel(crisp, inGrid(level - 1, face, back.xy, uint(back.z)), 0);
        light += (near + far * (1 - near.a)) * 0.25;
    }
    // No canto de uma sala, cada parede enche só parte do bloco, e pela outra parte entraria a luz de fora.
    light *= min(2, 1 / max(light.a, 0.01));
    return true;
}

[shader("fragment")]
float4 lightFragment(Screen in, uniform LightPush push) : SV_Target {
    Frame* frame = push.frame;
    const uint2 pixel = uint2(in.position.xy);
    const uint side = gridSide * gridTiles;
    const uint face = pixel.x / side;
    const uint2 tile = (pixel % side) / gridSide;
    const uint3 cell = uint3(pixel % gridSide, tile.y * gridTiles + tile.x);
    uint* sums = push.blocks + ((((cell.z * gridSide + cell.y) * gridSide + cell.x) * 6 + face) * 4);
    const uint count = sums[3] & 0xffff;
    if (count == 0) return 0;
    // Cada face inteira é vista por quatro pontos.
    const float cover = saturate(float(count) / 4);
    // Em grupos, para a placa pular vários de uma vez.
    const uint3 group = cell / 4;
    if (push.quarter < 4 && frame.grid.before != 0 && ((group.x + group.y * 2 + cell.z) & 3) != push.quarter) {
        Grid* past = frame.past.grid;
        const float3 p = (frame.grid.corners[push.level] - past.corners[push.level]) / past.cells[push.level] + float3(cell) + 0.5;
        if (all(p > 0) && all(p < float(gridSide)) && past.cells[push.level] == frame.grid.cells[push.level]) {
            const float4 old = textures[frame.grid.before].SampleLevel(crisp, inGrid(push.level, face, p.xy, uint(p.z)), 0);
            if (old.a > 0) return old * (cover / old.a);
        }
    }
    float4 whole;
    if (push.level > 0 && frame.grid.before != 0 && fromSmaller(frame, push.level, face, float3(cell), whole)) return whole;
    if (buried(push, int3(cell), face)) return float4(0, 0, 0, cover);
    const Sums own = sumsAt(sums);
    float3 normal = 0;
    normal[face / 2] = (face & 1) == 0 ? 1 : -1;
    const float size = frame.grid.cells[push.level];
    // Onde a superfície passa: no meio do bloco, a ponta de uma parede que entra no telhado veria o sol de fora.
    const float3 at = frame.grid.corners[push.level] + (float3(cell) + own.place) * size + normal * (size * 0.05);
    const float sun = dot(normal, frame.sunFrom.xyz);
    float3 light = allLamps(frame, at, normal);
    if (sun > 0) light += frame.sunLight.xyz * (sun * sunlight(frame, at, normal));
    // O que já rebateu no quadro anterior rebate outra vez. No primeiro não há o que rebater.
    if (frame.grid.before != 0) {
        // Cada bloco olha para outros lados, sempre os mesmos: a média dos vizinhos vê todos, e nada treme.
        const int3 place = int3(round(frame.grid.corners[push.level] / size)) + int3(cell);
        const float2 noise = float2(pattern(uint2(place.xy + place.z * int2(5, 3) + 65536)),
                                    pattern(uint2(place.zy + place.x * int2(3, 7) + 65536)));
        light += gathered(frame.past, frame.grid.before, at, normal, noise, 4, push.level == 0);
    }
    return float4(own.albedo * dyedBelow(frame, at) * (light + own.glow) * cover, cover);
}

// --- Cada ponto da tela junta o que chega ---

struct GatherPush {
    Frame* frame;
    uint depth;
    uint normals;
    uint raw;
    uint past;       // o resultado do quadro anterior; o alfa conta quantos ele soma
    uint pastAhead;  // e a que distância estava cada ponto dele
    uint fresh;      // 1 = não há quadro anterior
};

struct Gathered {
    float4 light : SV_Target0;
    float2 ahead : SV_Target1;
};

float2 toScreen(float2 uv) { return float2(uv.x * 2 - 1, 1 - uv.y * 2); }

[shader("fragment")]
Gathered gatherFragment(Screen in, uniform GatherPush push) {
    const float depth = textures[push.depth].SampleLevel(crisp, in.uv, 0).r;
    if (depth <= 0) return { 0, 0 };
    Frame* frame = push.frame;
    const float3 at = frame.place(toScreen(in.uv), depth);
    float3 normal = unfolded(textures[push.normals].SampleLevel(crisp, in.uv, 0).xy);
    const uint2 cell = uint2(in.position.xy);
    // O sorteio anda um passo por vez que o ponto segue raios. De quatro em quatro quadros, 0.7549 quase não sairia do
    // lugar, e a luz ficaria um décimo mais fraca.
    const float2 fixed = float2(pattern(cell), pattern(cell.yx + uint2(1, 2))), stride = float2(0.7549, 0.5698);
    float2 noise = frac(fixed + frame.turn * stride);
    // Quando a luz acaba de mudar não há soma que sirva: mais raios de uma vez a substituem.
    const uint rays = 1 + uint(frame.stirred * 7);
    const float ahead = frame.ahead(depth);
    if (push.fresh != 0) return { float4(gathered(frame, frame.grid.atlas, at, normal, noise, rays, true), 1), ahead };
    // Segue o mesmo lugar da cena no quadro anterior, se ele aparecia lá.
    const float4 p = frame.past.clip.apply(frame.past.rounded(frame.unrounded(at)));
    const float2 size = sizeOf(push.past);
    const float2 before = float2(p.x / p.w * 0.5 + 0.5, 0.5 - p.y / p.w * 0.5) * size - 0.5;
    const float expected = frame.past.ahead(p.z / p.w);
    const float slack = 0.05 + 0.03 * abs(expected);
    float4 sum = 0;
    float weights = 0;
    for (uint i = 0; i < 4; ++i) {
        const float2 cell2 = floor(before) + float2(i & 1, i >> 1);
        if (any(cell2 < 0) || any(cell2 >= size)) continue;
        const float2 near = 1 - abs(cell2 - before);
        const float off = abs(textures[push.pastAhead].Load(int3(int2(cell2), 0)).r - expected);
        const float weight = off < slack ? near.x * near.y : 0;
        sum += textures[push.past].Load(int3(int2(cell2), 0)) * weight;
        weights += weight;
    }
    if (weights >= 0.05) sum /= weights;
    // Onde a soma já é boa, só um quarto da tela segue raios a cada quadro, ou um oitavo em uma tela rápida. Em
    // quadrados, para a placa pular vários pontos de uma vez.
    const uint2 square = cell / 8;
    if (sum.a >= 8 && frame.stirred <= 0) {
        const uint parts = frame.quick != 0 ? 8 : 4, turn = frame.quick != 0 ? frame.quick - 1 : uint(frame.turn);
        if (((square.x + square.y * (parts / 2) + turn) & (parts - 1)) != 0) return { sum, ahead };
        noise = frac(fixed + float(turn / parts) * stride);
    }
    const float3 now = gathered(frame, frame.grid.atlas, at, normal, noise, rays, true);
    if (weights < 0.05) return { float4(now, 1), ahead };
    const float count = min(sum.a, lerp(31, 2, frame.stirred)) + 1;
    return { float4(lerp(sum.rgb, now, 1 / count), count), ahead };
}

// Do tamanho da metade ao da tela: a média dos vizinhos que estão na mesma superfície.
[shader("fragment")]
float4 smoothFragment(Screen in, uniform GatherPush push) : SV_Target {
    const float depth = textures[push.depth].SampleLevel(crisp, in.uv, 0).r;
    if (depth <= 0) return 0;
    Frame* frame = push.frame;
    const float2 size = sizeOf(push.raw);
    const float3 at = frame.place(toScreen(in.uv), depth);
    const float3 normal = unfolded(textures[push.normals].SampleLevel(crisp, in.uv, 0).xy);
    const float slack = 0.02 + frame.ahead(depth) * 0.02;
    const float2 middle = in.uv * size - 0.5;
    const float2 nearest = round(middle);
    float3 sum = 0;
    float weights = 0;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            const float2 there = (clamp(nearest + float2(x, y), 0, size - 1) + 0.5) / size;
            const float other = textures[push.depth].SampleLevel(crisp, there, 0).r;
            if (other <= 0) continue;
            const float off = abs(dot(frame.place(toScreen(there), other) - at, normal)) / slack;
            const float same = saturate(dot(normal, unfolded(textures[push.normals].SampleLevel(crisp, there, 0).xy)));
            // Uma janela de 4 por 4 que desliza: cada um dos 16 sorteios conta sempre o mesmo.
            const float2 tent = saturate(2.5 - abs(nearest + float2(x, y) - middle));
            const float weight = (exp(-off * off) * pow(same, 8) + 0.005) * tent.x * tent.y;
            sum += textures[push.raw].SampleLevel(crisp, there, 0).rgb * weight;
            weights += weight;
        }
    }
    return float4(sum / max(weights, 1e-6), 1);
}
