#pragma once
#include <string>

#include "base/error.hpp"
#include "estado/model.hpp"
#include "estado/sprite.hpp"

namespace adam {

// Um sprite como modelo: um retângulo em pé para cada quadro, com os pés na origem. O desenho mostra só o do
// momento. image e relief são os PNGs; relief vazio é nenhum.
[[nodiscard]] Result<ModelFile> modelOf(const Sprite& sprite, const std::string& image,
                                        const std::string& relief);

}  // namespace adam
