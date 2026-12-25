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

struct Instance {
    float4 rows[3];  // do modelo para o mundo
    float4 tint;     // cor e brilho próprio
    uint image;
    uint relief;     // 0 = liso
    uint2 unused;

    float3 place(float3 p) {
        const float4 v = float4(p, 1);
        return float3(dot(rows[0], v), dot(rows[1], v), dot(rows[2], v));
    }
    // Com escala desigual, a direção da superfície estica ao contrário da posição.
    float3 turn(float3 n) {
        const float3 x = float3(rows[0].x, rows[1].x, rows[2].x);
        const float3 y = float3(rows[0].y, rows[1].y, rows[2].y);
        const float3 z = float3(rows[0].z, rows[1].z, rows[2].z);
        return normalize(x * (n.x / dot(x, x)) + y * (n.y / dot(y, y)) + z * (n.z / dot(z, z)));
    }
};

struct ShadowView {
    Matrix matrix;
    float4 tile;   // canto e tamanho no atlas, de 0 a 1
    float4 texel;  // x: lado de um ponto da sombra, em metros, a 1 metro (ou fixo, no sol)
};

struct Lamp {
    float3 at;
    float reach;
    float3 light;
    uint firstView;  // seis vistas: +x, -x, +y, -y, +z, -z
};

// Um ponto do rastro na água.
struct Wake {
    float2 at;  // x e skin
    float breadth;
    float strength;
    float time;
    uint joined;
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
    float4* traits;   // o que render/water.cpp mediu em cada ponto: espessura, céu à vista, comprimento
    float* us;        // o u de cada fileira da malha
    float* xs;        // e a distância de cada coluna até center
    uint traitAges;
    uint traitPoints;
    float seabed;
    uint wakeCount;
    Wake* wakes;
    float4 wakeArea;
};

struct Frame {
    Matrix clip;
    float4 sunFrom;
    float4 sunLight;
    float4 skyLight;
    float4 groundLight;
    Lamp* lamps;
    ShadowView* views;  // a primeira é a do sol
    uint lampCount;
    uint atlas;
    Water* water;
    float4 eye;        // w: distância do plano mais perto; 0 = sem perspectiva
    float4 right;      // metade da largura vista, a um metro da câmera (ou fixa, sem perspectiva)
    float4 up;
    float4 forward;    // w: alcance, sem perspectiva
    float4 backdrop;
    float4 zenith;     // w: nuvens
    uint dome;
    uint shapes;       // 1 = tudo em cinza
    float time;
    uint sea;          // 1 = há água, e só então water vale

    // Para onde olha um ponto da tela, de -1 a 1. Anda um metro para dentro dela.
    float3 ray(float2 screen) {
        return eye.w > 0 ? forward.xyz + right.xyz * screen.x + up.xyz * screen.y : forward.xyz;
    }
    // Onde está o que a câmera vê ali, com a profundidade dada.
    float3 place(float2 screen, float depth) {
        if (eye.w > 0) return eye.xyz + ray(screen) * (eye.w / max(depth, 1e-6));
        return eye.xyz + right.xyz * screen.x + up.xyz * screen.y + forward.xyz * (forward.w * (1 - 2 * depth));
    }
};

// Pontos vazados do desenho não aparecem nem fazem sombra.
static const float cutout = 0.5;

float3 toLight(float3 c) {
    return select(c <= 0.04045, c / 12.92, pow((c + 0.055) / 1.055, 2.4));
}

#endif
