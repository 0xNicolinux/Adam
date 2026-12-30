#pragma once
#include <cstdint>

#include "render/frame_data.hpp"
#include "render/scene.hpp"

namespace adam {

// As caixinhas de ar: colunas, linhas e fatias. Iguais em shaders/mist.slang.
constexpr std::uint32_t mistColumns = 128;
constexpr std::uint32_t mistRows = 72;
constexpr std::uint32_t mistAcross = 8;
constexpr std::uint32_t mistDown = 6;

// Prepara a neblina do quadro, se a cena tem alguma.
void addMist(const Scene& scene, FrameInput& input);
// Quanto o quadro pesa na soma e que sorteio ele usa. turn: quantos quadros a neblina já soma.
void turnMist(MistData& mist, std::uint32_t turn);

}  // namespace adam
