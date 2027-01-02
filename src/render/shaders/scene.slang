// A cena como a CPU a envia. Cada struct tem uma igual em render/frame_data.hpp.
#ifndef SCENE
#define SCENE
#include "render/shaders/table.slang"

struct Vertex {
    float3 at;
    float u;
    float3 normal;
    float v;
};

// Os ossos que levam um vértice, e quanto cada um pesa: dois números de 16 bits em cada uint.
struct Hold {
    uint joints[2];
    uint weights[2];
};

// Do modelo em repouso para a pose: três linhas, como em Instance.
struct Bone {
    float4 rows[3];
};

static const uint repeated = 8;

struct Instance {
    float4 rows[3];  // do modelo para o mundo
    float4 past[3];  // e no quadro anterior
    float4 tint;     // cor e brilho próprio
    uint image;
    uint relief;     // 0 = liso
    float opacity;
    uint kind;       // 1: a imagem tem partes meio transparentes; 2: é um plano, visto dos dois lados; 4: as marcas
                     // pegam nele; repeated: a imagem se repete fora de 0 a 1; a partir do bit 8, o número do terreno em Frame, contando de 1
    uint bones;      // onde começam os ossos dele, contando de 1; 0 = não segue nenhum
    uint pastBones;  // e os do quadro anterior
    float gloss;     // de fosco, 0, a espelho, 1; 0 não brilha
    float soft;      // quanto a luz atravessa a beirada da sombra, como na pele
    float metal;     // de 0 a 1
    uint finish;     // imagem: o verde multiplica o quanto é fosco, e o azul, metal; 0 = não há
    uint extra;      // imagem que só o shader do jogo lê; 0 = não há
    uint spare;
    float3 dials;    // os números do shader do jogo
    float free;
    float3 dialTint;
    float free2;

    bool repeats() { return (kind & repeated) != 0; }
    float3 place(float3 p) {
        const float4 v = float4(p, 1);
        return float3(dot(rows[0], v), dot(rows[1], v), dot(rows[2], v));
    }
    float3 placeBefore(float3 p) {
        const float4 v = float4(p, 1);
        return float3(dot(past[0], v), dot(past[1], v), dot(past[2], v));
    }
    // Com escala desigual, a direção da superfície estica ao contrário da posição.
    float3 turn(float3 n) {
        const float3 x = float3(rows[0].x, rows[1].x, rows[2].x);
        const float3 y = float3(rows[0].y, rows[1].y, rows[2].y);
        const float3 z = float3(rows[0].z, rows[1].z, rows[2].z);
        return direction(x * (n.x / dot(x, x)) + y * (n.y / dot(y, y)) + z * (n.z / dot(z, z)), float3(0, 1, 0));
    }
};

// A pose no vértice: a média dos ossos dele. first conta de 1; 0 deixa o vértice no lugar.
Bone boneAt(Bone* bones, Hold* holds, uint first, uint vertex) {
    Bone sum = { { float4(1, 0, 0, 0), float4(0, 1, 0, 0), float4(0, 0, 1, 0) } };
    if (first == 0) return sum;
    sum = { { float4(0), float4(0), float4(0) } };
    const Hold hold = holds[vertex];
    for (uint i = 0; i < 4; ++i) {
        const uint shift = (i & 1) * 16;
        const float weight = float((hold.weights[i / 2] >> shift) & 0xffff) / 65535;
        if (weight <= 0) continue;
        const Bone bone = bones[first - 1 + ((hold.joints[i / 2] >> shift) & 0xffff)];
        for (uint row = 0; row < 3; ++row) sum.rows[row] += bone.rows[row] * weight;
    }
    return sum;
}
float3 bent(Bone bone, float3 p, float w) {
    const float4 v = float4(p, w);
    return float3(dot(bone.rows[0], v), dot(bone.rows[1], v), dot(bone.rows[2], v));
}

// O planeta redondo (render/curve.hpp): quanto um lugar baixa, visto de curve.xyz.
float dropAt(float4 curve, float3 at) {
    const float2 off = at.xz - curve.xz;
    return dot(off, off) * curve.w * 0.5;
}
// Onde um raio cruza uma altura: ele começa above metros acima dela, sobe rise por metro e, com o chão curvo, mais bow
// vezes o quadrado do caminho. 1e9 = nunca.
float crossing(float above, float rise, float bow) {
    const float inside = rise * rise - 4 * bow * above;
    if (inside < 0 || (above > 0 && rise >= 0)) return 1e9;
    const float under = above > 0 ? sqrt(inside) - rise : -(rise + sqrt(inside));
    return abs(under) < 1e-9 ? 1e9 : 2 * above / under;
}
float3 rounded(float4 curve, float3 at) { return at - float3(0, dropAt(curve, at), 0); }

struct ShadowView {
    Matrix matrix;
    float4 tile;   // canto e tamanho no atlas, de 0 a 1
    float4 texel;  // x: lado de um ponto da sombra, em metros, a 1 metro (ou fixo, no sol); z: espaço entre as leituras
    float4 now;    // a hora e a tabela de sorteios, para o shader do jogo
    float4 curve;  // a câmera e, em w, 1 sobre o raio do planeta
};

struct Lamp {
    float3 at;
    float reach;
    float3 light;
    uint firstView;  // seis vistas: +x, -x, +y, -y, +z, -z; noShadow se ela não faz sombra
};

// Um ponto do rastro na água.
struct Wake {
    float2 at;  // x e skin
    float breadth;
    float strength;
    float time;
    uint joined;
};

// O que boia e afunda a água embaixo dele.
struct Hull {
    float3 at;
    float halfLong;
    float3 along;
    float halfWide;
    float3 up;
    float deep;
    float3 side;
    float froth;
};

// A onda e o mar em volta dela. O corte é o de estado/wave.hpp.
struct Water {
    float3 at;
    float age;
    float peel;
    float travel;
    float aging;
    float clarity;
    float3 deep;
    float center;     // o x em volta do qual a malha é mais fina
    float3 shallow;
    uint shadow;      // a profundidade da água vista pelo sol
    uint ages;
    uint points;
    uint columns;
    uint rows;
    ShadowView sun;
    float4* net;      // distância, altura e espuma, uma fileira por idade
    float4* traits;   // o que render/water.cpp mediu em cada ponto: espessura, céu à vista, comprimento, ponta do lábio
    float* us;        // o u de cada fileira da malha
    float* xs;        // e a distância de cada coluna até center
    uint traitAges;
    uint traitPoints;
    float seabed;
    uint wakeCount;
    Wake* wakes;
    float4 wakeArea;
    Hull* hulls;
    uint hullCount;
    float size;  // multiplica o corte da onda
    float low;   // a parte do mar que é desta onda, em z
    float high;
    float facing;  // cosseno e seno do giro do mar em volta da origem
    float aside;
    float ragged;  // quanto a idade varia ao longo da crista
    uint swellCount;
    float4 swells[4];  // o que cruza o mar: rumo em x e z, giro de agora e altura

    // O mar é a cena girada: nele a crista corre em x e as ondas andam para +z.
    float3 toWorld(float3 p) { return float3(facing * p.x + aside * p.z, p.y, facing * p.z - aside * p.x); }
    float3 crest() { return float3(facing, 0, -aside); }
};

// Uma textura de um terreno. slope vai em graus, e above, em metros.
struct GroundLayer {
    uint image;
    uint relief;
    float scale;  // quantas vezes ela se repete em um metro
    float gloss;
    float2 slope;
    float2 above;
    uint paint;   // 1 a 6: a cor das imagens pintadas que a mostra
    uint spare[3];
};
struct Ground {
    uint paints[2];
    uint count;
    uint spare;
    GroundLayer layers[8];
};

// Os cubos de blocos da luz rebatida (grid.slang).
struct Grid {
    float3 corners[5];
    float cells[5];
    uint atlas;
    uint before;  // a luz deles no quadro anterior; 0 = não há
};

// Uma marca (decals.slang): os eixos da caixa, divididos por meio lado.
struct Decal {
    float3 at;
    float show;
    float3 right;
    float gloss;
    float3 up;
    float metal;
    float3 forward;
    uint image;
    float3 tint;
    uint relief;
};

// A neblina (mist.slang).
struct Fog {
    float3 at;
    float thick;
    float3 right;  // os eixos da caixa, divididos por meio lado
    float edge;
    float3 up;
    float unused;
    float3 forward;
    float spare;
    float3 color;
    float last;
};
struct Mist {
    float3 color;
    float thick;     // quanto ela apaga por metro
    float3 wind;
    float top;
    float fade;
    float patches;
    float patchSize;
    float forward;
    float near;      // onde ficam as fatias
    float far;
    float curve;     // 0 = todas iguais
    float part;      // quanto deste quadro entra na soma
    Fog* fogs;
    uint count;
    uint before;     // o quadro anterior; 0 = não há
    uint summed;     // a neblina pronta; 0 = ainda não
    uint turn;       // muda o sorteio a cada quadro
    uint sunnyBefore;  // e quanto do ar estava ao sol
    uint unused;
};

// Iguais em render/frame_data.hpp.
struct Ring {
    float2 at;     // na água, em metros a partir do meio dela
    float age;     // segundos desde que algo a tocou
    float height;
};
struct Pool {
    float3 at;      // o meio da face de cima, sem ondas
    float clear;    // metros até a cor dela tomar conta
    float3 right;   // os eixos da caixa
    float waves;    // altura das ondas, em metros
    float3 up;
    float waveSize; // comprimento da maior, em metros
    float3 forward;
    float foam;     // até que fundura há espuma na beira
    float3 half;    // meia largura, a fundura inteira e meio comprimento
    float top;      // o mais alto que uma onda chega
    float3 color;
    float time;
    float2 wind;    // para onde as ondas vão; 0 = para todo lado
    float2 flow;    // quanto a água anda, em metros por segundo
    Ring* rings;
    uint ringCount;
    float ringReach;  // a soma das alturas dos anéis
    float4 kinds[7];  // de cada onda: rumo vezes 2π sobre o comprimento, giro de agora e altura
};

// Um pedaço de modelo na cena dos raios.
struct RayPart {
    Vertex* vertices;  // já na pose
    uint* indices;
    uint instance;
    uint own;          // 1 = tem um shader do jogo
};

// Uma foto do céu em volta.
struct SkyPhoto {
    uint image;   // 0 = não há
    float turn;   // em voltas
};

struct Frame {
    Matrix clip;
    float4 sunFrom;  // w: quanto do disco dele se vê
    float4 sunLight;
    float4 skyLight;
    float4 groundLight;
    Lamp* lamps;
    ShadowView* views;  // as quatro primeiras são do sol
    uint lampCount;
    uint sunShadow;
    Water* water;
    float4 eye;        // w: distância do plano mais perto; 0 = sem perspectiva
    float4 right;      // metade da largura vista, a um metro da câmera (ou fixa, sem perspectiva)
    float4 up;
    float4 forward;    // w: alcance, sem perspectiva
    float4 backdrop;   // w: em quantos metros o ar cobre o que está atrás; 0 = limpo
    float4 zenith;     // w: nuvens
    uint dome;
    uint shapes;       // 1 = tudo em cinza
    float time;
    uint sea;          // 1 = há água, e só então water vale
    float2 jitter;     // desvio deste quadro, menor que um ponto; o antisserrilhado soma vários
    uint noise;        // a tabela de sorteios
    uint lampShadow;
    Frame* past;       // o quadro anterior, com os números dele
    uint* clusters;    // que lâmpadas alcançam cada pedaço da vista: um bit por lâmpada
    uint occlusion;    // quanto da luz do ambiente e do sol chega a cada ponto da tela
    float turn;        // o número do desvio: troca os sorteios de cada quadro
    uint depth;        // a distância do que já foi desenhado, para os transparentes
    uint hard;         // 1 = pixel art puro: cada ponto da imagem inteiro, sem misturar
    Ground* grounds;   // os terrenos à vista
    Grid* grid;
    float bounce;      // de 0, só a luz do céu, a 1, a que rebate na cena
    uint bounced;      // a que chega a cada ponto da tela
    float subject;     // a que distância está o que a câmera olha
    float barred;      // quanto uma onda tapa essa linha, de 0 a 1
    Mist* mist;        // só vale onde misty diz
    uint misty;
    uint decalCount;
    Decal* decals;       // na ordem em que uma cobre a outra
    uint* decalClusters; // como clusters
    Pool* ponds;         // as águas que devolvem luz ao que está em volta, sem os anéis
    uint pondCount;
    float stirred;       // de 1, a luz acabou de mudar, a 0: o que os quadros anteriores somaram dela vale menos
    RayPart* rayParts;
    Instance* instances;
    uint2 solids;        // o endereço da cena dos raios; 0 = a placa não os segue
    SkyPhoto photos[2];
    float photoMix;
    float photoPower;
    uint2 around;      // a luz do céu em volta (.hdr), de cada uma das duas fotos; 0 = não há
    float2 aroundTurn; // em voltas
    float aroundPower;
    float shafts;      // raios de sol entre as coisas
    float4 air;        // o ar: a que distância começa, quanto rala por metro de altura, o máximo que cobre, o halo do sol
    float4 airTint;    // w: quanto as nuvens escurecem o chão
    float4 sheet;      // a camada de nuvens: base, topo, quanto cobre e quanto apaga por metro; 0 = não há
    float4 sheetTint;  // w: o tamanho delas
    float4 sheetWind;  // w: em quantos passos o olhar as atravessa

    float bend;        // 1 sobre o raio do planeta; 0 = plano
    float dip;         // quantos radianos o horizonte fica abaixo da altura dos olhos
    uint rippled;      // as ondinhas do vento na água
    uint quick;        // de 1 a 512, o número do quadro em uma tela rápida, em que cada um pode somar menos; 0 = não é

    // Do mundo plano das regras do jogo para o redondo que se vê, e de volta. Tudo o que a tela guarda está no redondo.
    float3 rounded(float3 at) { return ::rounded(float4(eye.xyz, bend), at); }
    float3 unrounded(float3 at) { return at + float3(0, dropAt(float4(eye.xyz, bend), at), 0); }
    // Para onde uma direção aponta em relação ao horizonte, que desce quando a câmera sobe.
    float3 fromHorizon(float3 dir) {
        if (dip <= 0) return dir;
        const float high = asin(clamp(dir.y, -1, 1)), near = saturate(1 - high / (4 * dip));
        const float up = min(high + dip * (high < 0 ? 1 : near * near), 1.5707963);
        const float2 flat = dir.xz * rsqrt(max(dot(dir.xz, dir.xz), 1e-12)) * cos(up);
        return float3(flat.x, sin(up), flat.y);
    }

    // Quanto do ar cobre o que está neste lugar, de 0 a 1.
    float veil(float3 at) {
        if (backdrop.w <= 0) return 0;
        const float3 path = unrounded(at) - eye.xyz;
        const float whole = length(path), far = max(whole - air.x, 0);
        float thick = far / backdrop.w;
        if (air.y > 0) {
            // O ar rala com a altura: a soma ao longo do caminho.
            const float rise = path.y / max(whole, 1e-3) * far * air.y;
            thick *= exp(-max(eye.y, 0) * air.y) * (abs(rise) > 1e-3 ? (1 - exp(-rise)) / rise : 1);
        }
        return min(1 - exp(-thick), air.z);
    }

    // Onde um lugar da cena cai na tela, já com o desvio.
    float4 onScreen(float3 at) {
        const float4 p = clip.apply(at);
        return float4(p.xy + jitter * p.w, p.zw);
    }

    // Para onde olha um ponto da tela, de -1 a 1. Anda um metro para dentro dela.
    float3 ray(float2 seen) {
        const float2 screen = seen - jitter;
        return eye.w > 0 ? forward.xyz + right.xyz * screen.x + up.xyz * screen.y : forward.xyz;
    }
    // Quantos metros à frente da câmera está o que tem essa profundidade.
    float ahead(float depth) {
        return eye.w > 0 ? eye.w / max(depth, 1e-6) : forward.w * (1 - 2 * depth);
    }
    // Um lugar do ar, a tantos metros à frente da câmera, sem o desvio.
    float3 inAir(float2 screen, float ahead) {
        if (eye.w > 0) return eye.xyz + (forward.xyz + right.xyz * screen.x + up.xyz * screen.y) * ahead;
        return eye.xyz + right.xyz * screen.x + up.xyz * screen.y + forward.xyz * ahead;
    }
    // Onde está o que a câmera vê ali, com a profundidade dada.
    float3 place(float2 seen, float depth) {
        const float2 screen = seen - jitter;
        if (eye.w > 0) return eye.xyz + ray(seen) * (eye.w / max(depth, 1e-6));
        return eye.xyz + right.xyz * screen.x + up.xyz * screen.y + forward.xyz * (forward.w * (1 - 2 * depth));
    }
};

// A luz do céu em volta. blur é a largura do que se vê, em voltas: de 0, nítido, a 1, a luz que chega a uma superfície
// virada para lá (render/skylight.cpp).
float3 skyAround(Frame* frame, float3 dir, float blur) {
    static const float wide = 512, last = 5;
    const float level = clamp(log2(max(blur * wide, 1)), 0, last);
    const float half = 0.5 * exp2(ceil(level)) / (wide / 2);  // a borda de cima não emenda com a de baixo
    const float2 at = float2(atan2(dir.x, -dir.z) / 6.2831853 + 0.5, clamp(acos(clamp(dir.y, -1, 1)) / 3.1415927, half, 1 - half));
    float3 sum = textures[frame.around.x].SampleLevel(tiled, at + float2(frame.aroundTurn.x, 0), level).rgb;
    if (frame.around.y != 0) sum = lerp(sum, textures[frame.around.y].SampleLevel(tiled, at + float2(frame.aroundTurn.y, 0), level).rgb, frame.photoMix);
    return sum * frame.aroundPower;
}
// A cor do ar para um lado: a do horizonte ali, mais clara perto do sol.
float3 airToward(Frame* frame, float3 dir) {
    const float near = max(dot(dir, frame.sunFrom.xyz), 0);
    dir = frame.fromHorizon(dir);
    float3 color = frame.backdrop.xyz;
    if (frame.around.x != 0) color = skyAround(frame, normalize(float3(dir.x, max(dir.y, 0.03), dir.z)), 0.045) * frame.airTint.xyz;
    if (frame.air.w <= 0) return color;
    return color + frame.sunLight.xyz * (frame.air.w * (0.11 * pow(near, 6) + 0.28 * pow(near, 48)));
}
// O ar no caminho até um ponto da cena: ao longe tudo toma a cor do horizonte.
float3 throughAir(Frame* frame, float3 color, float3 at) {
    const float share = frame.veil(at);
    return share > 0 ? lerp(color, airToward(frame, normalize(at - frame.eye.xyz)), share) : color;
}
// A luz do ambiente em uma superfície virada para normal, sem contar o que a tapa.
float3 ambient(Frame* frame, float3 normal) {
    if (frame.around.x != 0) return skyAround(frame, normal, 1) + frame.groundLight.xyz * saturate(0.5 - 0.5 * normal.y);
    return lerp(frame.groundLight.xyz, frame.skyLight.xyz, normal.y * 0.5 + 0.5);
}

// O que as passadas da cena pintam. O alfa da luz diz quanto o ponto muda sozinho: 0 se é sólido.
struct Painted {
    float4 light : SV_Target0;
    float2 motion : SV_Target1;
};

// Quanto um ponto andou na tela desde o quadro anterior, de 0 a 1 em cada lado.
float2 moved(float4 now, float4 then) {
    return (now.xy / now.w - then.xy / max(then.w, 1e-4)) * float2(0.5, -0.5);
}

// Dezesseis valores que não se repetem em cada quadrado de 4 por 4.
float pattern(uint2 cell) {
    static const uint order[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
    return (float(order[(cell.y & 3) * 4 + (cell.x & 3)]) + 0.5) / 16;
}

// Um sorteio por ponto em que cada quadrado de 3 por 3 já cobre tudo por igual (Jimenez, 2014).
float scattered(uint2 cell) { return frac(52.9829189 * frac(dot(float2(cell), float2(0.06711056, 0.00583715)))); }

// normalize() de um vetor nulo não dá número nenhum, e o ponto sai preto: um galho mais fino que um ponto da tela tem normais que
// se anulam. Aqui, vale o outro.
float3 direction(float3 v, float3 other) {
    const float long2 = dot(v, v);
    return long2 > 1e-20 ? v * rsqrt(long2) : other;
}

// Uma direção em dois números, de -1 a 1: um octaedro aberto.
float2 folded(float3 n) {
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    return n.z >= 0 ? n.xy : (1 - abs(n.yx)) * select(n.xy >= 0, 1.0, -1.0);
}
float3 unfolded(float2 p) {
    float3 n = float3(p, 1 - abs(p.x) - abs(p.y));
    const float back = saturate(-n.z);
    n.xy += select(n.xy >= 0, -back, back);
    return normalize(n);
}

// Pontos vazados do desenho não aparecem nem fazem sombra.
static const float cutout = 0.5;

float3 toLight(float3 c) {
    return select(c <= 0.04045, c / 12.92, pow((c + 0.055) / 1.055, 2.4));
}

#endif
