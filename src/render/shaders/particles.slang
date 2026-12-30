// Fumaça, faíscas, poeira: cada partícula é uma conta a partir do número dela e do tempo, sem memória.
#include "render/shaders/grid.slang"
#include "render/shaders/light.slang"
#include "render/shaders/mist.slang"
#include "render/shaders/sparks.slang"
#include "render/shaders/veil.slang"

struct Push {
    Frame* frame;
    Emitter* emitter;
    ShadowView* view;  // só ao desenhar as sombras
};
[[vk::push_constant]] Push push;

// No mar, o borrifo que passa entre a câmera e o que ela olha rareia, como o lábio: ele não apaga quem surfa.
float spared(Frame* frame, float3 at) {
    if (frame.sea == 0 || frame.subject <= 0 || frame.eye.w <= 0) return 1;
    const float3 away = at - frame.eye.xyz;
    const float far = length(away);
    const float central = smoothstep(0.9, 0.975, dot(away / max(far, 1e-3), normalize(frame.forward.xyz)));
    return 1 - 0.75 * central * smoothstep(1.05, 0.9, far / frame.subject);
}

struct Varying {
    float4 position : SV_Position;
    float2 corner;
    float ahead;
    nointerpolation float size;
    nointerpolation float3 light;
    nointerpolation float cover;
    nointerpolation float3 sun;       // o que vem do sol, separado de light
    nointerpolation float2 sunward;   // e o lado de onde ele vem, na imagem
};

[shader("vertex")]
Varying particleVertex(uint vertex : SV_VulkanVertexID) {
    static const float2 corners[6] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
    const Varying none = { float4(2, 2, 2, 1), 0, 0, 0, 0, 0 };
    Frame* frame = push.frame;
    const Emitter e = *push.emitter;
    Spark spark;
    if (!sparkAt(e, int(vertex / 6), spark)) return none;
    const float3 at = frame.rounded(spark.at);
    const float size = spark.size, turn = spark.turn;

    float3 right = normalize(frame.right.xyz), up = normalize(frame.up.xyz);
    const float3 side = right * cos(turn) + up * sin(turn);
    up = up * cos(turn) - right * sin(turn);
    right = side;
    float tall = size;
    if (e.stretch > 0) {
        // Rápida, ela vira um risco na direção em que voa.
        const float3 toEye = frame.eye.w > 0 ? normalize(frame.eye.xyz - at) : -normalize(frame.forward.xyz);
        // Quem conta é a velocidade em relação à câmera: a que corre junto com ela vê a gota quase parada.
        const float passed = frame.time - frame.past.time;
        float3 pan = passed > 1e-4 ? (frame.eye.xyz - frame.past.eye.xyz) / passed : 0;
        if (dot(pan, pan) > 3600) pan = 0;
        const float3 passing = spark.speed - pan;
        const float3 seen = passing - toEye * dot(passing, toEye);
        const float fast = length(seen);
        if (fast > 1e-3) {
            up = seen / fast;
            right = cross(up, toEye);
            tall += fast * e.stretch * 0.5;
        }
    }
    const float4 middle = frame.clip.apply(at);
    const float2 corner = corners[vertex % 6];
    const float4 position = frame.onScreen(at + right * (corner.x * size) + up * (corner.y * tall));
    // Perto demais da câmera uma partícula taparia a tela.
    const float clear = frame.eye.w > 0 ? saturate((middle.w - frame.eye.w - size) / max(size * 2, 0.2)) : 1;
    const float cover = spark.cover * clear * spared(frame, at);
    if (cover <= 0) return none;

    // A sombra é a do ponto dela virado para o sol: a dela mesma não a escurece.
    float3 sun = sunlight(frame, at + frame.sunFrom.xyz * size, 0) * 0.5;
    // Atrás da onda chega o que a água deixa passar.
    if (frame.sea != 0) {
        const float3 leaked = frame.water.shallow * 0.14 + 0.055;
        sun = max(sun * lit(frame.water.shadow, frame.water.sun, at, 0), leaked);
    }
    const float3 light = gatheredInAir(frame, at) + fromLamps(frame, middle, at, 0, 1) + e.glow;
    const float3 color = lerp(e.colorStart, e.colorEnd, spark.part);
    const float2 sunward = float2(dot(frame.sunFrom.xyz, right), -dot(frame.sunFrom.xyz, up) * size / max(tall, 1e-4));
    return { position, corner, frame.ahead(position.z / position.w), size, light * color, cover, frame.sunLight.xyz * sun * color, sunward };
}

[shader("fragment")]
Veiled particleFragment(Varying in) {
    const Emitter e = *push.emitter;
    float4 color = float4(1, 1, 1, 0);
    float reached = 1;
    if (e.image != 0) {
        Texture2D image = textures[NonUniformResourceIndex(e.image)];
        const float2 uv = float2(in.corner.x, -in.corner.y) * 0.5 + 0.5;
        color = image.Sample(smooth, uv);
        color.rgb = toLight(color.rgb);
        // Tem volume: o que está entre o sol e este ponto faz sombra nele.
        const float before = image.Sample(smooth, uv + in.sunward * 0.035).a + image.Sample(smooth, uv + in.sunward * 0.1).a;
        reached = lerp(1.15, 0.45, saturate(before * 0.5));
    } else {
        const float inside = saturate(1 - dot(in.corner, in.corner));
        color.a = inside * inside;
    }
    // Onde ela atravessa o chão ou uma parede, some aos poucos, como se tivesse volume.
    const float behind = in.ahead - sceneAhead(push.frame, in.position.xy);
    const float cover = color.a * in.cover * saturate(1 - behind / max(in.size, 1e-3));
    const float solid = cover * (1 - e.additive);
    const float3 seen = color.rgb * (in.light + in.sun * reached) * cover;
    return veiledAt(float4(throughMist(push.frame, seen, solid, in.position.xy, in.ahead), solid), in.ahead);
}

struct ShadowVarying {
    float4 position : SV_Position;
    float2 corner;
    nointerpolation float cover;
    nointerpolation uint id;
};

// A mesma partícula, virada para a luz.
[shader("vertex")]
ShadowVarying particleShadowVertex(uint vertex : SV_VulkanVertexID) {
    static const float2 corners[6] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
    const Emitter e = *push.emitter;
    Spark spark;
    if (!sparkAt(e, int(vertex / 6), spark)) return { float4(2, 2, 2, 1), 0, 0, 0 };
    const float2 corner = corners[vertex % 6];
    const Matrix matrix = push.view.matrix;
    const float3 right = normalize(matrix.rows[0].xyz), up = normalize(matrix.rows[1].xyz);
    const float3 side = right * cos(spark.turn) + up * sin(spark.turn), top = up * cos(spark.turn) - right * sin(spark.turn);
    const float4 position = matrix.apply(rounded(push.view.curve, spark.at) + (side * corner.x + top * corner.y) * spark.size);
    return { position, corner, spark.cover * (1 - e.additive), uint(spark.id) };
}

[shader("fragment")]
void particleShadowFragment(ShadowVarying in) {
    const Emitter e = *push.emitter;
    float shape = 0;
    if (e.image != 0) {
        shape = textures[NonUniformResourceIndex(e.image)].SampleLevel(smooth, float2(in.corner.x, -in.corner.y) * 0.5 + 0.5, 0).a;
    } else {
        const float inside = saturate(1 - dot(in.corner, in.corner));
        shape = inside * inside;
    }
    // Furos que a borda macia mistura. Cada partícula fura em lugares diferentes: duas juntas tapam mais que uma.
    const uint2 cell = uint2(in.position.xy) + uint2(in.id * 7, in.id * 3 + in.id / 4);
    if (shape * in.cover < pattern(cell)) discard;
}
