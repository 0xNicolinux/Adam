# Junta as licenças do que entra no executável em licencas.txt, que vai dentro dele. O doctest e o Slang não
# entram: um só roda nos testes, e o outro, ao compilar shaders.
set(texto "Adam ${PROJECT_VERSION}\n\n")
file(READ ${PROJECT_SOURCE_DIR}/LICENSE licenca)
string(APPEND texto "${licenca}")
foreach(par
    "Luau|${luau_SOURCE_DIR}/LICENSE.txt" "Jolt Physics|${jolt_SOURCE_DIR}/LICENSE" "SDL|${sdl_SOURCE_DIR}/LICENSE.txt"
    "RmlUi|${rmlui_SOURCE_DIR}/LICENSE.txt" "FreeType|${freetype_SOURCE_DIR}/docs/FTL.TXT"
    "Lato|${CMAKE_SOURCE_DIR}/tests/jogos/telas/LatoLatin.LICENSE.txt" "miniaudio|${miniaudio_SOURCE_DIR}/LICENSE"
    "JetBrains Mono|${CMAKE_SOURCE_DIR}/src/app/opening_letters.OFL.txt"
    "nlohmann/json|${json_SOURCE_DIR}/LICENSE.MIT" "LodePNG|${lodepng_SOURCE_DIR}/LICENSE"
    "meshoptimizer|${meshoptimizer_SOURCE_DIR}/LICENSE.md" "bc7enc|${bc7enc_SOURCE_DIR}/LICENSE"
    "OpenLibm|${openlibm_SOURCE_DIR}/LICENSE.md" "volk|${volk_SOURCE_DIR}/LICENSE.md"
    "vk-bootstrap|${vkbootstrap_SOURCE_DIR}/LICENSE.txt" "Vulkan Memory Allocator|${vma_SOURCE_DIR}/LICENSE.txt"
    "Vulkan-Headers|${vulkan_headers_SOURCE_DIR}/LICENSE.md")
  string(REPLACE "|" ";" par "${par}")
  list(GET par 0 nome)
  list(GET par 1 arquivo)
  file(READ ${arquivo} licenca)
  string(APPEND texto "\n\n======== ${nome} ========\n\n${licenca}")
endforeach()
file(WRITE ${PROJECT_BINARY_DIR}/licencas/licencas.txt "${texto}")
