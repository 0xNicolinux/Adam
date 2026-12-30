// O que se faz com uma camada inteira da interface: levar a outra, borrar, mudar as cores, fazer sombra.
#include "render/shaders/table.slang"

struct Push {
    float4 rows[4];  // colors: a matriz; shadow: a cor em rows[0]
    float2 shift;    // de onde ler, em pontos do destino
    float2 along;    // blur: um passo, em pontos da origem
    float spread;    // blur: o desvio padrão, em pontos da origem
    uint kind;       // 0: cópia; 1: colors; 2: blur; 3: shadow; 4: mask
    uint source;
    uint other;  // mask: a máscara; na cópia, o recorte, ou 0
    float2 size;  // do destino, para ampliar e reduzir
};
[[vk::push_constant]] Push push;

struct Varying {
    float4 position : SV_Position;
};

[shader("vertex")]
Varying filterVertex(uint vertex : SV_VulkanVertexID) {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return { float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1) };
}

float4 read(float2 uv) { return textures[push.source].SampleLevel(smooth, uv, 0); }

[shader("fragment")]
float4 filterFragment(Varying in) : SV_Target {
    const float2 pixel = in.position.xy + push.shift;
    const float2 uv = pixel / push.size;
    if (push.kind == 1) {
        const float4 c = read(uv);
        return saturate(float4(dot(push.rows[0], c), dot(push.rows[1], c), dot(push.rows[2], c), dot(push.rows[3], c)));
    }
    if (push.kind == 2) {
        const float2 step = push.along / sizeOf(push.source);
        const int reach = int(ceil(push.spread * 3));
        float4 sum = 0;
        float weights = 0;
        for (int i = -reach; i <= reach; ++i) {
            const float weight = exp(-0.5 * i * i / (push.spread * push.spread));
            sum += read(uv + step * i) * weight;
            weights += weight;
        }
        return sum / weights;
    }
    if (push.kind == 3) return any(uv < 0) || any(uv > 1) ? 0 : push.rows[0] * read(uv).a;
    if (push.kind == 4) return read(uv) * textures[push.other].SampleLevel(smooth, uv, 0).a;
    // Fora da origem não há nada: ela pode ser menor que o destino.
    const float4 c = any(uv < 0) || any(uv > 1) ? 0 : read(uv);
    return push.other != 0 ? c * textures[push.other].Load(int3(int2(in.position.xy), 0)).r : c;
}
