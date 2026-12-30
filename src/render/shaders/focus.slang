// O desfoque de uma lente: o que está fora da distância de foco se espalha em um disco.
#include "render/shaders/scene.slang"

struct Push {
    Frame* frame;
    uint light;
    uint depth;
    uint veiled;   // a distância dos transparentes; 0 = não há
    uint ahead;    // um sobre a distância de cada ponto
    uint reach;    // o maior disco do que está antes do foco, em blocos de 16 pontos
    uint3 lighter; // light com metade do lado, um quarto e um oitavo
    float focus;   // a distância nítida, em metros
    float blur;    // o raio do disco ao longe, em parte da altura da tela
};
[[vk::push_constant]] Push push;

struct Varying {
    float4 position : SV_Position;
    float2 uv;
};

[shader("vertex")]
Varying focusVertex(uint vertex : SV_VulkanVertexID) {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return { float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1), uv };
}

// A distância do mais perto em volta deste ponto e a dele mesmo, já preparadas por aheadFragment.
float2 distancesAt(float2 uv) { return 1 / max(textures[push.ahead].SampleLevel(crisp, uv, 0).xy, 1e-4); }
float aheadAt(float2 uv) { return distancesAt(uv).x; }

// O raio do disco, em pontos: zero em foco, e quase constante ao longe, como em uma lente de verdade.
float discOf(float away, float tall) {
    return min(abs(1 - push.focus / max(away, 1e-3)), 1.5) * push.blur * tall;
}

// Um sobre a distância do que se vê. A luz já foi somada ao longo dos quadros, e a profundidade é só deste: a beira de um
// objeto cai ora nele, ora no fundo. Para quem lê de longe vale o mais perto em volta, ou a luz do objeto se espalharia
// como se fosse do fundo. Para o próprio ponto vale a dele, ou a beira ganharia um contorno nítido.
[shader("fragment")]
float2 aheadFragment(Varying in) : SV_Target {
    const float2 size = sizeOf(push.depth);
    const float own = textures[push.depth].SampleLevel(crisp, in.uv, 0).r;
    float nearest = own, farthest = own;
    float2 to = in.uv, from = in.uv;
    for (int i = 0; i < 25; ++i) {
        const float2 there = in.uv + float2(i % 5 - 2, i / 5 - 2) / size;
        const float depth = textures[push.depth].SampleLevel(crisp, there, 0).r;
        if (depth > nearest) { nearest = depth; to = there; }
        if (depth < farthest) { farthest = depth; from = there; }
    }
    // Só se a luz daqui já tem um pouco da do objeto: senão este ponto é mesmo do fundo.
    const float3 back = textures[push.light].SampleLevel(crisp, from, 0).rgb;
    const float3 toward = textures[push.light].SampleLevel(crisp, to, 0).rgb - back;
    const float3 light = textures[push.light].SampleLevel(crisp, in.uv, 0).rgb;
    const bool some = dot(light - back, toward) > 0.04 * dot(toward, toward);
    const bool bright = length(light - back) > 0.15 * length(back) + 0.01;  // de uma luz forte, 1% já se vê
    if (!some && !bright) nearest = own;
    const float2 solid = float2(nearest > 0 ? 1 / max(push.frame.ahead(nearest), 1e-3) : 1e-4,
                                own > 0 ? 1 / max(push.frame.ahead(own), 1e-3) : 1e-4);
    if (push.veiled == 0) return solid;
    // Um transparente conta na medida em que cobre o que está atrás.
    const float2 veil = textures[push.veiled].SampleLevel(smooth, in.uv, 0).xy;
    return lerp(solid, max(solid, veil.y / max(veil.x, 1e-3)), saturate(veil.y));
}

// Metade do lado, com a cor já multiplicada pelo peso dela, que fica no alfa. Um ponto nítido quase não pesa: a cor dele
// não pode sujar o desfoque do que está atrás.
[shader("fragment")]
float4 halveFragment(Varying in) : SV_Target {
    const float2 size = sizeOf(push.light);
    float4 sum = 0;
    for (uint i = 0; i < 4; ++i) {
        const float2 there = in.uv + (float2(i & 1, i >> 1) - 0.5) / size;
        const float weight = 1e-4 + saturate(discOf(aheadAt(there), size.y) * 0.5 - 0.25);
        sum += float4(textures[push.light].SampleLevel(smooth, there, 0).rgb, 1) * weight * 0.25;
    }
    return sum;
}
[shader("fragment")]
float4 halveAgainFragment(Varying in) : SV_Target { return textures[push.light].SampleLevel(smooth, in.uv, 0); }

// O maior disco antes do foco em cada bloco de 16 por 16 pontos. Além do foco não precisa: lá, quem está mais longe tem
// o disco maior, e já procura até onde o dele alcança.
[shader("fragment")]
float2 reachFragment(Varying in) : SV_Target {
    const float2 size = sizeOf(push.ahead);
    const float2 corner = floor(in.position.xy) * 16;
    float widest = 0;
    for (uint i = 0; i < 256; ++i) {
        const float away = aheadAt((corner + float2(i % 16, i / 16) + 0.5) / size);
        if (away < push.focus) widest = max(widest, discOf(away, size.y));
    }
    return float2(widest, 0);
}

// O maior disco dos blocos em volta que chega até este.
[shader("fragment")]
float2 spreadFragment(Varying in) : SV_Target {
    const int2 here = int2(in.position.xy), size = int2(sizeOf(push.reach));
    const int far = min(int(ceil(push.blur * sizeOf(push.ahead).y * 1.5 / 16)) + 1, 10);
    float widest = 0;
    for (int y = -far; y <= far; ++y) {
        for (int x = -far; x <= far; ++x) {
            const float disc = textures[push.reach].Load(int3(clamp(here + int2(x, y), 0, size - 1), 0)).x;
            const float gap = length(max(abs(float2(x, y)) - 1, 0)) * 16;
            if (disc > gap) widest = max(widest, disc);
        }
    }
    return float2(widest, 0);
}

// Uma espiral do centro para fora: cada leitura só conta se o disco dela chega até aqui.
[shader("fragment")]
float4 focusFragment(Varying in) : SV_Target {
    const float2 size = sizeOf(push.light);
    const float away = distancesAt(in.uv).y;
    const float own = discOf(away, size.y);
    static const float golden = 2.39996323;
    // Até onde vale procurar: o disco deste ponto, ou o de alguém na frente que chega até aqui.
    float widest = max(own, textures[push.reach].Load(int3(int2(in.position.xy) / 16, 0)).x);
    widest += 1;
    // Os anéis têm a mesma largura: perto do ponto as leituras são mais juntas, para um disco pequeno na frente de
    // um grande também ter bastante delas. Cada uma vale pela área do anel dela.
    static const int reads = 96;
    const float ring = widest / (float(reads) + 0.5);
    const float middle = ring * ring * 0.25;
    float4 rest = float4(textures[push.light].SampleLevel(crisp, in.uv, 0).rgb, 1) * (middle / max(own * own, middle));
    float4 front = 0;
    for (int i = 1; i <= reads; ++i) {
        const float radius = ring * float(i);
        const float2 there = in.uv + float2(cos(float(i) * golden), sin(float(i) * golden)) * radius / size;
        const float other = aheadAt(there);
        // O que está atrás aparece pela beira deste ponto, e nunca vaza por cima dele se ele estiver nítido.
        const float disc = max(other > away ? own : discOf(other, size.y), 0.5);
        // As leituras se afastam para fora da espiral: cada uma vê a média do espaço até a vizinha. Sem isso, um ponto
        // muito claro vira uma porção de pontinhos.
        const float apart = sqrt(6.2831853 * radius * ring), edge = max(apart, 1);
        const float part = smoothstep(radius - edge, radius + edge, disc) * 2 * radius * ring / (disc * disc);
        float4 seen = float4(textures[push.light].SampleLevel(smooth, there, 0).rgb, 1);
        if (apart > 1.5) {
            const uint from = push.lighter[apart < 3 ? 0 : (apart < 6 ? 1 : 2)];
            seen = textures[NonUniformResourceIndex(from)].SampleLevel(smooth, there, 0);
        }
        const float4 light = float4(seen.rgb / max(seen.a, 1e-6), 1) * part;
        const float nearer = saturate((away - other) / (away * 0.04));
        front += light * nearer;
        rest += light * (1 - nearer);
    }
    // O que está na frente cobre este ponto na medida em que o disco dele chega aqui.
    const float3 behind = rest.rgb / rest.a;
    return float4(front.a > 0 ? lerp(behind, front.rgb / front.a, saturate(front.a)) : behind, 1);
}
