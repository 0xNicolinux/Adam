# adam_core (regras, sem SDL) → adam_media (janela, desenho, som, entrada) → adam

# --- Lua, compilado como C++: um erro de Lua vira exceção e os destrutores rodam.
file(GLOB lua_files ${lua_SOURCE_DIR}/src/*.c)
list(FILTER lua_files EXCLUDE REGEX "/(lua|luac|lstate|ltablib)\\.c$")
list(APPEND lua_files core/lua_fixo.c)
set_source_files_properties(${lua_files} PROPERTIES LANGUAGE CXX)
add_library(adam_lua STATIC ${lua_files})
target_include_directories(adam_lua SYSTEM PUBLIC ${lua_SOURCE_DIR}/src)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(adam_lua PRIVATE -w)
endif()

# --- Bibliotecas adam.*, embutidas num só trecho. A ordem importa: base vem primeiro.
set(api "")
foreach(part base tempo mapa corpo fases luta arte interface opcoes jogo)
  set(file ${CMAKE_CURRENT_SOURCE_DIR}/api/${part}.lua)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${file})
  file(READ ${file} text)
  # Um texto por arquivo: o MSVC limita o tamanho de cada literal.
  string(APPEND api "  {\"adam/${part}.lua\", R\"lua(${text})lua\"},\n")
endforeach()
file(CONFIGURE OUTPUT api.hpp @ONLY CONTENT
"#pragma once
// Gerado a partir de src/api.
struct ApiPart { const char *name, *code; };
constexpr ApiPart apiParts[] = {
@api@};
")

add_library(adam_core STATIC core/json.cpp core/script.cpp core/physics.cpp core/game.cpp)
target_include_directories(adam_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
  PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(adam_core PUBLIC adam_lua nlohmann_json::nlohmann_json PRIVATE box2d::box2d)

# --- Fontes padrão embutidas, para o executável não depender de caminhos.
set(fonts ${CMAKE_CURRENT_SOURCE_DIR}/fonts)
set(fonts_header ${CMAKE_CURRENT_BINARY_DIR}/embedded_fonts.hpp)
add_custom_command(OUTPUT ${fonts_header}
  COMMAND ${CMAKE_COMMAND} -DSOURCE=${fonts} -DOUTPUT=${fonts_header} -P ${fonts}/embed.cmake
  DEPENDS ${fonts}/embed.cmake ${fonts}/NotoSans-Regular.ttf ${fonts}/NotoSans-Bold.ttf
    ${fonts}/Arrows.ttf)

# --- Shaders do palco e da tela, já compilados em media/palco/spv (veja tools/shaders.py).
set(palco ${CMAKE_CURRENT_SOURCE_DIR}/media/palco)
set(smaa ${CMAKE_CURRENT_SOURCE_DIR}/third_party/smaa/tabelas.bin)
file(GLOB spv CONFIGURE_DEPENDS ${palco}/spv/*.spv)
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/shaders.hpp
  COMMAND ${CMAKE_COMMAND} -DSOURCE=${palco} -DTABLES=${smaa} -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/shaders.hpp
    -P ${palco}/embed.cmake
  DEPENDS ${palco}/embed.cmake ${smaa} ${spv})

add_library(adam_media STATIC media/assets.cpp media/shapes.cpp media/canvas.cpp media/placa.cpp
  media/commands.cpp media/effects.cpp media/audio.cpp media/input.cpp media/palco/palco.cpp
  media/palco/recursos.cpp media/palco/acervo.cpp media/palco/ruido.cpp media/palco/pipelines.cpp
  media/palco/quadro.cpp media/palco/figuras.cpp media/palco/chao.cpp media/palco/passadas.cpp
  media/palco/comandos.cpp ${fonts_header} ${CMAKE_CURRENT_BINARY_DIR}/shaders.hpp)
target_include_directories(adam_media PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(adam_media PUBLIC adam_core SDL3::SDL3
  SDL3_ttf::SDL3_ttf SDL3_mixer::SDL3_mixer)

add_executable(adam app/main.cpp app/player.cpp)
target_link_libraries(adam PRIVATE adam_media)

# Comprime a arte do palco (tools/folhas.py). O jogo pronto não precisa dele.
add_executable(folhas folhas/main.cpp third_party/bc7enc/bc7enc.cpp)
target_link_libraries(folhas PRIVATE adam_media)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  set_source_files_properties(third_party/bc7enc/bc7enc.cpp PROPERTIES COMPILE_OPTIONS "-w")
endif()

foreach(target adam_core adam_media adam folhas)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  elseif(MSVC)
    target_compile_options(${target} PUBLIC /utf-8)
  endif()
endforeach()
if(MINGW)
  target_link_options(adam PRIVATE -static)
  target_link_options(folhas PRIVATE -static)
endif()
