#pragma once
#include <cstdint>

#include "base/image.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"

namespace adam {

// Cada passada acrescenta a si mesma ao plano do quadro. input precisa viver até ele ser desenhado.

// Devolve o atlas com a profundidade vista por cada luz.
GraphTexture addShadows(Graph& graph, PipelineId pipeline, const FrameInput& input);
// Devolve a cena iluminada, em luz sem teto.
GraphTexture addSurfaces(Graph& graph, PipelineId pipeline, const FrameInput& input, Extent size,
                         GraphTexture atlas);
// O que a última passada mostra. O padrão é a imagem final; o resto serve para ver etapas.
enum class ToneMode : std::uint32_t { final, depth, light };
GraphTexture addTones(Graph& graph, PipelineId pipeline, Extent size, GraphTexture source, ToneMode mode,
                      float exposure);

}  // namespace adam
