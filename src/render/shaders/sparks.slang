// Onde está cada partícula: uma conta a partir do número dela e do tempo.
#pragma once
#include "render/shaders/noise.slang"
#include "render/shaders/scene.slang"

// Igual a SparkLeg em estado/spark.hpp.
struct Leg {
    float3 at;
    float age;      // quantos segundos depois de nascer este trecho começa
    float3 speed;
    float resting;  // 1 = parou aqui
};

// Igual a EmitterData em render/frame_data.hpp.
struct Emitter {
    float3 at;
    float rate;        // quantas nascem por segundo
    float3 launch;     // velocidade ao nascer
    float lifetime;
    float3 scatter;    // e quanto ela varia para cada lado
    float drag;
    float3 area;       // o tamanho da caixa em que nascem
    float pull;        // para baixo, em m/s²
    float3 drift;      // velocidade de quem solta
    float phase;       // há quantos segundos a mais nova nasceu
    float3 colorStart;
    float sizeStart;
    float3 colorEnd;
    float sizeEnd;
    float density;
    float glow;
    float additive;
    float spin;
    float stretch;
    int newest;        // o número da mais nova
    int last;          // e o da última que nasce
    uint image;
    uint seed;
    uint slots;        // de quantas são os voos em legs; 0 = elas não batem
    Leg* legs;         // quatro por partícula
    float3 veer;       // para que lado quem solta vira: o eixo, vezes radianos por segundo
    uint unused;
};

// Uma partícula viva.
struct Spark {
    float3 at;
    float3 speed;
    float age;
    float part;     // de 0, ao nascer, a 1, quando some
    float size;     // metade do lado, em metros
    float cover;    // o quanto ela tapa, de 0 a 1
    float turn;     // o ângulo dela
    int id;
};

// O quanto andou, com o ar segurando, quem saiu a 1 m/s; e quem só cai, a 1 m/s².
float2 travelled(float drag, float age) {
    if (drag < 0.01) return float2(age, age * age * 0.5);
    const float went = (1 - exp(-drag * age)) / drag;
    return float2(went, (age - went) / drag);
}

float3 turned(float3 v, float3 axis, float angle) {
    return v * cos(angle) + cross(axis, v) * sin(angle) + axis * dot(axis, v) * (1 - cos(angle));
}

// A que nasceu há back partículas. Falso se ela não existe ou já sumiu.
bool sparkAt(Emitter e, int back, out Spark spark) {
    spark = {};
    const int id = e.newest - back;
    if (id < 0 || id > e.last) return false;
    const int seed = int(e.seed);
    const float2 a = dice2(int3(id, seed, 1)), b = dice2(int3(id, seed, 2)), c = dice2(int3(id, seed, 3)), d = dice2(int3(id, seed, 4));
    const float age = e.phase + float(back) / e.rate;
    const float part = age / (e.lifetime * lerp(0.7, 1, d.x));
    if (part >= 1) return false;
    float3 at = e.at + e.area * (float3(b.y, c) - 0.5) - e.drift * age;
    float3 speed = e.launch + e.scatter * (float3(a, b.x) * 2 - 1);
    float since = age;
    bool resting = false;
    if (e.slots > 0) {
        Leg* legs = e.legs + uint(id) % e.slots * 4;
        uint now = 0;
        for (uint i = 1; i < 4; ++i) {
            if (legs[i].age > 0 && legs[i].age <= age) now = i;
        }
        const Leg leg = legs[now];
        at = leg.at;
        speed = leg.speed;
        since = age - leg.age;
        resting = leg.resting > 0;
    } else {
        // Quem solta virou desde então: a partícula saiu de onde ele estava, para onde ele olhava.
        const float pace = length(e.veer);
        if (pace > 1e-4) {
            const float3 axis = e.veer / pace;
            const float3 along = axis * dot(axis, e.drift), across = e.drift - along;
            const float angle = pace * age;
            at = e.at + turned(e.area * (float3(b.y, c) - 0.5), axis, -angle) - along * age
                - across * (sin(angle) / pace) + cross(axis, across) * ((1 - cos(angle)) / pace);
            speed = turned(speed, axis, -angle);
        }
    }
    const float2 went = travelled(e.drag, since);
    spark.at = at + (resting ? 0 : speed * went.x - float3(0, e.pull * went.y, 0));
    spark.speed = resting ? 0 : speed * exp(-e.drag * since) - float3(0, e.pull * (e.drag < 0.01 ? since : went.x), 0);
    spark.age = age;
    spark.part = part;
    spark.size = lerp(e.sizeStart, e.sizeEnd, part) * lerp(0.75, 1.25, d.y) * 0.5;
    spark.cover = e.density * smoothstep(0, 0.12, part) * (1 - smoothstep(0.55, 1, part));
    // Parada no chão, ela não gira mais.
    const float spun = resting ? age - since : age;
    spark.turn = (d.x * 2 - 1) * 3.14159 * (e.spin != 0 ? 1 : 0) + e.spin * spun * (d.y - 0.5) * 2;
    spark.id = id;
    return true;
}
