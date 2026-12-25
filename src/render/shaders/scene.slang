// A cena como a CPU a envia. Cada struct tem uma igual em render/frame_data.hpp.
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
    uint2 unused;
};

// Pontos vazados do desenho não aparecem nem fazem sombra.
static const float cutout = 0.5;

float3 toLight(float3 c) {
    return select(c <= 0.04045, c / 12.92, pow((c + 0.055) / 1.055, 2.4));
}
