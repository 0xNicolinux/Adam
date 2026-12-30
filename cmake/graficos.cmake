# As dependências de imagem e som que são só alguns arquivos.
add_library(adam_png STATIC ${lodepng_SOURCE_DIR}/lodepng.cpp)
target_include_directories(adam_png SYSTEM PUBLIC ${lodepng_SOURCE_DIR})

add_library(adam_bc7enc STATIC ${bc7enc_SOURCE_DIR}/bc7enc.cpp ${bc7enc_SOURCE_DIR}/rgbcx.cpp)
target_include_directories(adam_bc7enc SYSTEM PUBLIC ${bc7enc_SOURCE_DIR})
# Sempre otimizado: sem isso, cada imagem levaria muitos segundos no preset memoria.
target_compile_options(adam_bc7enc PRIVATE -w -O2)

find_package(Threads REQUIRED)
add_library(adam_miniaudio STATIC ${PROJECT_SOURCE_DIR}/cmake/miniaudio.c)
target_include_directories(adam_miniaudio SYSTEM PUBLIC ${miniaudio_SOURCE_DIR})
# Só o dispositivo e os leitores de arquivo.
target_compile_definitions(adam_miniaudio PUBLIC MA_NO_ENCODING MA_NO_ENGINE MA_NO_NODE_GRAPH
  MA_NO_RESOURCE_MANAGER MA_NO_GENERATION)
target_link_libraries(adam_miniaudio PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
target_compile_options(adam_miniaudio PRIVATE -w)

add_library(adam_vulkan STATIC ${volk_SOURCE_DIR}/volk.c ${vkbootstrap_SOURCE_DIR}/src/VkBootstrap.cpp
  ${PROJECT_SOURCE_DIR}/cmake/vma.cpp)
target_include_directories(adam_vulkan SYSTEM PUBLIC ${vulkan_headers_SOURCE_DIR}/include ${volk_SOURCE_DIR}
  ${vma_SOURCE_DIR}/include ${vkbootstrap_SOURCE_DIR}/src)
target_compile_definitions(adam_vulkan PUBLIC VK_NO_PROTOTYPES VMA_STATIC_VULKAN_FUNCTIONS=0
  VMA_DYNAMIC_VULKAN_FUNCTIONS=1)
target_link_libraries(adam_vulkan PUBLIC ${CMAKE_DL_LIBS})
target_compile_options(adam_vulkan PRIVATE -w)

# adam_shaders(alvo pasta [nomes com raios]) compila cada .slang que tem [shader(...)] e o entrega como
# <shaders/nome.hpp>, com o SPIR-V em um vetor chamado nome.
set(slangc ${slang_SOURCE_DIR}/bin/slangc${CMAKE_EXECUTABLE_SUFFIX})
function(adam_shaders alvo pasta)
  file(GLOB todos CONFIGURE_DEPENDS ${pasta}/*.slang)
  set(saida ${PROJECT_BINARY_DIR}/gerado/shaders)
  file(MAKE_DIRECTORY ${saida})
  foreach(arquivo ${todos})
    file(STRINGS ${arquivo} entradas REGEX "^\\[shader")
    if(NOT entradas)
      continue()
    endif()
    get_filename_component(nome ${arquivo} NAME_WE)
    add_custom_command(OUTPUT ${saida}/${nome}.hpp
      COMMAND ${slangc} ${arquivo} -I ${PROJECT_SOURCE_DIR}/src -target spirv -profile spirv_1_6 -O2 -warnings-as-errors all
        -warnings-disable 41012 # "o perfil foi ampliado": ele junta sozinho as capacidades que o shader usa
        -fvk-use-entrypoint-name -fvk-use-scalar-layout
        -source-embed-style u32 -source-embed-name ${nome} -o ${saida}/${nome}.hpp
      DEPENDS ${todos} VERBATIM COMMENT "Shader ${nome}")
    target_sources(${alvo} PRIVATE ${saida}/${nome}.hpp)
    # Os que seguem raios têm outra versão, só para as placas que sabem.
    if(NOT nome IN_LIST ARGN)
      continue()
    endif()
    add_custom_command(OUTPUT ${saida}/${nome}_rays.hpp
      COMMAND ${slangc} ${arquivo} -DRAYS -I ${PROJECT_SOURCE_DIR}/src -target spirv -profile spirv_1_6 -O2
        -warnings-as-errors all -warnings-disable 41012 -fvk-use-entrypoint-name -fvk-use-scalar-layout
        -source-embed-style u32 -source-embed-name ${nome}_rays -o ${saida}/${nome}_rays.hpp
      DEPENDS ${todos} VERBATIM COMMENT "Shader ${nome} com raios")
    target_sources(${alvo} PRIVATE ${saida}/${nome}_rays.hpp)
  endforeach()
  target_include_directories(${alvo} SYSTEM PRIVATE ${PROJECT_BINARY_DIR}/gerado)
endfunction()
