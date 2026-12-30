// A cena em blocos, com a luz que cada face deles devolve, e como juntar essa luz a partir de um ponto.
#ifndef GRID
#define GRID
#include "render/shaders/scene.slang"

// Iguais em render/bounce.hpp.
static const uint gridSide = 64;
static const uint gridLevels = 5;
static const uint gridTiles = 8;  // fatias por fileira na imagem

// Onde, na imagem, fica um lugar de uma fatia. face: +x, -x, +y, -y, +z, -z, para onde a superfície olha.
float2 inGrid(uint level, uint face, float2 p, uint slice) {
    const float2 inside = clamp(p, 0.5, float(gridSide) - 0.5);
    const float2 tile = float2(slice % gridTiles, slice / gridTiles) * float(gridSide);
    const float side = float(gridSide * gridTiles);
    return (float2(face, level) * side + tile + inside) / (side * float2(6, gridLevels));
}

float4 faceAt(uint atlas, uint level, uint face, float3 p) {
    const float deep = clamp(p.z - 0.5, 0, float(gridSide) - 1.001);
    const uint slice = uint(deep);
    const float4 a = textures[atlas].SampleLevel(smooth, inGrid(level, face, p.xy, slice), 0);
    const float4 b = textures[atlas].SampleLevel(smooth, inGrid(level, face, p.xy, slice + 1), 0);
    return lerp(a, b, deep - float(slice));
}

// A luz que vem de um lugar para quem o olha na direção dir, e quanto ele tapa. p e from vão em blocos, e from é
// de onde se olha: a face virada para cá de um bloco que ficou atrás não conta. first: é o primeiro passo.
// back: as costas das superfícies, no lugar da frente; as do bloco de onde se sai também ficaram atrás.
// unsure: não se sabe se o que está na fileira de quem olha ficou à frente ou atrás: tapa, mas a luz não entra. known
// diz de quanto do que tapa a luz é sabida.
float4 blockAt(uint atlas, uint level, float3 p, float3 dir, float3 from, bool first, bool back, bool3 unsure, out float known) {
    // De lado, um passo anda menos através da parede: a soma dos passos a tapa por igual em qualquer ângulo.
    // O primeiro começa no meio de um bloco, e vale também pela parte que ficou para trás.
    const float3 share = first ? sqrt(abs(dir)) : abs(dir);
    float4 sum = 0;
    known = 0;
    for (uint axis = 0; axis < 3; ++axis) {
        if (abs(dir[axis]) < 0.02) continue;
        const uint face = axis * 2 + ((dir[axis] > 0) != back ? 1 : 0);
        float3 q = p;
        const float own = floor(from[axis]) + 0.5 + (back ? sign(dir[axis]) : 0);
        q[axis] = first ? own : (dir[axis] > 0 ? max(q[axis], own) : min(q[axis], own));
        const float gone = abs(q[axis] - own);
        if (unsure[axis] && gone < 1) {
            q[axis] = own;
            sum.a += faceAt(atlas, level, face, q).a * (1 - gone) * share[axis];
            if (gone <= 0) continue;
            q[axis] = own + sign(dir[axis]);
        }
        float4 here = faceAt(atlas, level, face, q) * (share[axis] * (unsure[axis] ? min(gone, 1) : 1));
        if (!unsure[axis] && !back && gone < 1 && here.a > 0) {
            // Se o bloco de quem olha tem também a face oposta, esta pode ser a de fora da parede em que ele encosta.
            q[axis] = own;
            const float both = saturate(faceAt(atlas, level, face ^ 1, q).a * 5) * (1 - gone);
            sum.a += here.a * both;
            here *= 1 - both;
        }
        sum += here;
        known += here.a;
    }
    // Entre dois blocos a mistura mostra só parte de uma parede inteira.
    sum *= 1.7;
    known *= 1.7 / max(sum.a, 1);
    return sum / max(sum.a, 1);
}

// Há algo por perto deste lugar, a menos de meio bloco? p vai em blocos.
bool isNear(uint atlas, uint level, float3 p, float3 dir) {
    for (uint axis = 0; axis < 3; ++axis) {
        if (abs(dir[axis]) < 0.02) continue;
        if (faceAt(atlas, level, axis * 2 + (dir[axis] > 0 ? 1 : 0), p).a > 0) return true;
    }
    return false;
}

// A luz do céu e do chão distante em uma direção.
float3 openLight(Frame* frame, float3 dir) {
    float3 light = lerp(frame.groundLight.xyz, frame.skyLight.xyz, saturate(dir.y * 0.75 + 0.5));
    if (frame.around.x != 0) light = skyAround(frame, dir, 0.12) + frame.groundLight.xyz * saturate(-dir.y);
    return light;
}

// Segue um cone que se alarga spread metros a cada metro. Devolve a luz que chega e, no alfa, quanto dele
// escapou de tudo. normal é a da superfície de onde ele sai, ou 0 no ar. noise espalha a troca entre um alcance e o
// seguinte. far: até onde ele foi.
float4 alongCone(Frame* frame, uint atlas, float3 from, float3 normal, float3 dir, float spread, float noise, out float far) {
    Grid* grid = frame.grid;
    float3 light = 0;
    float left = 1;
    float seen = 0;
    // Uma parede em blocos nunca tapa tudo: o pouco que resta não pode virar luz do céu dentro de casa.
    static const float lost = 0.1;
    // O primeiro passo é curto: um maior pularia a parede em que esta superfície encosta.
    const float start = 0.15 + noise * 0.4;
    float t = grid.cells[0] * start;
    uint nearest = gridLevels;
    float known;
    for (uint step = 0; step < 56 && left > lost; ++step) {
        const float wide = max(t * spread, grid.cells[0]);
        // Um cone fino, de espelho, também passa a blocos maiores ao longe: senão os passos acabam no caminho.
        const float least = float(step) / 11;
        uint level = uint(clamp(max(log2(wide / grid.cells[0]), least) + noise, 0, float(gridLevels - 1)));
        float3 p = 0;
        for (; level < gridLevels; ++level) {
            t = max(t, grid.cells[level] * start);
            // O bloco em que esta superfície está pode ter também o outro lado dela, ou o pedaço de outra parede que
            // ela esconde: a leitura fica à frente.
            const float lift = max(grid.cells[level] * 1.25 - t * dot(dir, normal), 0);
            p = (from + dir * t + normal * lift - grid.corners[level]) / grid.cells[level];
            const float3 rim = min(p, float(gridSide) - p);
            if (min(rim.x, min(rim.y, rim.z)) > 1 + noise * 4) break;
        }
        if (level == gridLevels) break;
        nearest = min(nearest, level);
        // Um bloco bem maior que os primeiros junta os dois lados do teto ou da parede perto de quem olha.
        const float4 here = blockAt(atlas, level, p, dir, (from - grid.corners[level]) / grid.cells[level] + normal, step == 0, false, level > nearest || abs(normal) > 0.7, known);
        light += here.rgb * left;
        seen += known * left;
        left *= 1 - here.a;
        // Ver as costas de uma superfície é ter atravessado algo sólido por um canto onde a frente falhou.
        if (level > 0) left *= 1 - blockAt(atlas, level, p + normal, dir, (from - grid.corners[level]) / grid.cells[level], false, true, false, known).a;
        // Mais que um bloco por passo pularia uma parede. No último cubo não há blocos maiores, e o cone corre.
        t += level + 1 < gridLevels ? grid.cells[level] * 0.8 : max(wide, grid.cells[level]) * 0.75;
    }
    far = t;
    const float rest = max(left - lost, 0) / (1 - lost);
    // Quase todo cone ou bate ou escapa. O meio-termo vem de um canto entre dois blocos, e ali conta como bater.
    const float escaped = rest * rest;
    // O que tapou sem mostrar a frente vale a cor do que se viu.
    return float4(light * ((1 - escaped) / max(seen, 0.25)), escaped);
}

// Quanto do céu aparece nesta direção, por um raio fino: em um cone largo, uma janela pequena some entre os blocos da
// parede. Pula o vazio com blocos quatro vezes maiores.
float openAlong(Frame* frame, uint atlas, float3 from, float3 normal, float3 dir, float noise) {
    Grid* grid = frame.grid;
    const float start = 0.15 + noise * 0.4;
    float t = grid.cells[0] * start, left = 1, known = 0;
    bool jumping = false;
    for (uint step = 0; step < 90; ++step) {
        // Fino até uns seis metros; dali em diante o que se perde já é pouco.
        const float wide = max(t * 0.02, (t - grid.cells[0] * 48) * 0.3);
        uint level = uint(clamp(log2(max(wide / grid.cells[0], 1)) + noise, 0, float(gridLevels - 1)));
        float3 p = 0;
        for (; level < gridLevels; ++level) {
            t = max(t, grid.cells[level] * start);
            const float lift = max(grid.cells[level] * 1.25 - t * dot(dir, normal), 0);
            p = (from + dir * t + normal * lift - grid.corners[level]) / grid.cells[level];
            const float3 rim = min(p, float(gridSide) - p);
            if (min(rim.x, min(rim.y, rim.z)) > 1 + noise * 4) break;
        }
        if (level == gridLevels) break;
        const uint broad = level + 2;
        if (step > 1 && broad < gridLevels && t > known) {
            const float3 q = (from + dir * t - grid.corners[broad]) / grid.cells[broad];
            const float3 rim = min(q, float(gridSide) - q);
            if (min(rim.x, min(rim.y, rim.z)) > 1 && !isNear(atlas, broad, q, dir)) {
                t += grid.cells[broad];
                jumping = true;
                continue;
            }
            known = t + grid.cells[broad] * 0.5;
            // O que ele achou pela frente pode estar meio passo atrás.
            if (jumping) t -= grid.cells[broad] * 0.5;
            if (jumping) {
                jumping = false;
                continue;
            }
        }
        float unused;
        const float3 own = (from - grid.corners[level]) / grid.cells[level];
        left *= 1 - blockAt(atlas, level, p, dir, own + normal, step == 0, false, abs(normal) > 0.7, unused).a;
        if (left < 0.1) return 0;
        if (level > 0) left *= 1 - blockAt(atlas, level, p + normal, dir, own, false, true, false, unused).a;
        t += grid.cells[level] * 0.8;
    }
    const float rest = max(left - 0.1, 0) / 0.9;
    return rest * rest;
}

float4 alongCone(Frame* frame, uint atlas, float3 from, float3 normal, float3 dir, float spread, float noise) {
    float far;
    return alongCone(frame, atlas, from, normal, dir, spread, noise, far);
}

// Uma base em volta de uma direção.
void sidesOf(float3 normal, out float3 side, out float3 along) {
    side = normalize(abs(normal.y) < 0.9 ? cross(normal, float3(0, 1, 0)) : cross(normal, float3(1, 0, 0)));
    along = cross(normal, side);
}

// Toda a luz que chega de volta em volta de uma superfície: a do céu à vista e a que as outras devolvem. thin: procura também
// o céu por janelas pequenas.
float3 gathered(Frame* frame, uint atlas, float3 at, float3 normal, float2 noise, uint count, bool thin) {
    float3 side, along;
    sidesOf(normal, side, along);
    // Sai do bloco em que a própria superfície está.
    const float3 from = at + normal * (frame.grid.cells[0] * 0.1);
    float3 sum = 0;
    for (uint i = 0; i < count; ++i) {
        const float ring = (float(i) + noise.x) / float(count);
        const float angle = float(i) * 2.399963 + noise.y * 6.2831853;
        const float3 dir = side * (sqrt(ring) * cos(angle)) + along * (sqrt(ring) * sin(angle)) + normal * sqrt(1 - ring);
        const float turn = frac(noise.x * 7 + float(i) * 0.618);
        float far;
        float4 cone = alongCone(frame, atlas, from, normal, dir, 0.4, turn, far);
        const float3 sky = openLight(frame, dir);
        // Quem bate logo, ainda nos blocos menores, bate de verdade.
        if (thin && cone.a < 0.4 && far > frame.grid.cells[0] * 8 && max(sky.r, max(sky.g, sky.b)) > 0.01) {
            const float open = openAlong(frame, atlas, from, normal, dir, turn);
            if (open > cone.a) cone = float4(cone.rgb * ((1 - open) / (1 - cone.a)), open);
        }
        sum += cone.rgb + sky * cone.a;
    }
    return sum / float(count);
}

// O mesmo em um ponto do ar, que recebe de todo lado: para fumaça.
float3 gatheredInAir(Frame* frame, float3 at) {
    const float3 open = (ambient(frame, float3(0, 1, 0)) + ambient(frame, float3(0, -1, 0))) * 0.5;
    if (frame.bounce <= 0) return open;
    static const float3 ways[6] = { float3(1, 0, 0), float3(-1, 0, 0), float3(0, 1, 0), float3(0, -1, 0), float3(0, 0, 1), float3(0, 0, -1) };
    float3 sum = 0;
    for (uint i = 0; i < 6; ++i) {
        const float4 cone = alongCone(frame, frame.grid.atlas, at, 0, ways[i], 0.8, 0.5);
        sum += cone.rgb + openLight(frame, ways[i]) * cone.a;
    }
    return lerp(open, sum / 6, frame.bounce);
}

#endif
