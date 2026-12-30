#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "estado/schema.hpp"
#include "estado/space.hpp"

namespace adam {

// Um trecho do voo de uma partícula que bate: de onde ela saiu, com que velocidade e quantos segundos depois
// de nascer. O último vale até ela sumir. Igual a Leg em shaders/sparks.slang.
struct SparkLeg {
  Vec3 at;
  float age = 0;
  Vec3 speed;
  float resting = 0;  // 1 = parou aqui
};
// O primeiro é o do nascimento.
using SparkFlight = std::array<SparkLeg, 4>;

// Os voos de um emissor com ricochet. O da partícula de número n fica no lugar n % flights.size().
struct SparkTrail {
  EntityId id;
  std::vector<SparkFlight> flights;
};

// De onde solta um emissor que anda e vira: onde ele estava, e para onde olhava, age segundos atrás.
struct Behind {
  Vec3 at;
  Quat turn;
};
[[nodiscard]] Behind behind(Vec3 at, Vec3 drift, Vec3 veer, float age);

// O quanto andou, com o ar segurando, quem saiu a 1 m/s, e quem só cai, a 1 m/s².
struct Travelled {
  float went = 0, fell = 0;
};
[[nodiscard]] Travelled travelled(float drag, float age);

}  // namespace adam
