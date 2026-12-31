// O que o shader de um jogo enxerga. O arquivo dele define uma ou mais destas funções:
//   void surface(inout Paint paint, Spot spot)                    a cor e o acabamento de cada ponto
//   void bend(inout float3 at, inout float3 normal, Spot spot)    para onde vai cada vértice
//   float3 screen(View view)                                      a imagem pronta, ponto a ponto
// surface e bend valem para quem tem shader = "arquivo.slang" em look; screen, para screenShader no objeto state.
#ifndef CUSTOM
#define CUSTOM
#include "render/shaders/noise.slang"
#include "render/shaders/scene.slang"

// Um lugar de um objeto.
struct Spot {
    float3 at;      // na cena, em metros
    float3 local;   // no modelo, sem posição, giro nem escala
    float3 normal;  // para onde ele aponta, sem o relevo
    float2 uv;      // na imagem do objeto
    float time;     // segundos de partida; volta a zero a cada hora
    float3 dials;   // os números que o jogo pôs em dials
    float3 dialTint;
    float4 extra;   // o que shaderImage tem neste lugar, em sRGB; sem ela, ou em bend(), é tudo 0
    uint image;     // a imagem do objeto, para picture()
    uint table;     // interno
    bool repeats;
    // Só valem em surface() de quem deixa ver através: com eles, uma nuvem é percorrida por dentro e envolve o que há nela.
    float3 eye;       // a câmera
    float behind;     // a quantos metros dela está o sólido atrás deste ponto, seguindo o olhar; no céu, 1e9
    float3 sunFrom;   // para onde está o sol
    float3 sunLight;  // e a luz dele

    // Ruído suave, de 0 a 1, e o mesmo em quatro tamanhos somados.
    float noise(float3 p) { return bump(table, p); }
    float clouds(float3 p) { return layers(table, p); }
    // A imagem do objeto em outro lugar. Fora de surface(), use level.
    float4 picture(float2 uv, float level = 0) {
        Texture2D from = textures[NonUniformResourceIndex(image)];
        return repeats ? from.SampleLevel(tiled, uv, level) : from.SampleLevel(smooth, uv, level);
    }
};

// O que surface() pode mudar. Já vem com o que a engine desenharia.
struct Paint {
    float3 color;   // em luz, não em sRGB
    float3 normal;
    float gloss;    // de 0, fosco, a 1, espelho
    float metal;
    float3 glow;    // luz própria, somada
    float cover;    // menos que 0,5 some; em quem deixa ver através, é a opacidade
};

// Um ponto da imagem pronta.
struct View {
    float2 uv;      // de 0 a 1; y cresce para baixo
    float2 size;    // da imagem, em pontos
    float time;
    float3 dials;   // screenDials e screenTint, no objeto state
    float3 dialTint;
    uint image;     // interno
    uint depth;
    uint table;
    Frame* frame;

    // A imagem em outro lugar, com as cores como aparecem na tela.
    float3 color(float2 uv) { return textures[image].SampleLevel(smooth, clamp(uv, 0.5 / size, 1 - 0.5 / size), 0).rgb; }
    // A quantos metros da câmera está o que aparece ali; no céu, um número enorme.
    float ahead(float2 uv) {
        const float there = textures[depth].SampleLevel(crisp, uv, 0).r;
        return there > 0 ? frame.ahead(there) : 1e6;
    }
    float noise(float3 p) { return bump(table, p); }
    float clouds(float3 p) { return layers(table, p); }
};

// Um vértice como bend() o vê. at e normal já estão na cena.
Spot spotOf(Instance i, float3 at, float3 local, float3 normal, float2 uv, float time, uint table) {
    return { at, local, normal, uv, time, i.dials, i.dialTint, 0, i.image, table, i.repeats(), 0, 1e9, float3(0, 1, 0), 0 };
}

#endif
