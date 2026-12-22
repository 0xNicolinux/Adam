#pragma once
#include "core/json.hpp"
#include "mixer.hpp"

// Contrato de áudio comum ao 2D e ao 3D: scene.wav declara, s.sounds toca.
namespace adam {
void loadSounds(audio::Mixer &mixer, const std::string &dir, const J &scene);
void playSounds(audio::Mixer &mixer, const J &state);
} // namespace adam
