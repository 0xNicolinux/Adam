# Alvos por camada: core → audio/runtime → render2d ou render3d → apps.

# A biblioteca adam.* do Lua é escrita por assunto e embutida num só trecho.
# A ordem importa: base define adam e eventos define whole().
set(api_parts base eventos animacao camera efeitos caminhos colisao espaco3d jogo mira)
set(ADAM_API "")
foreach(part ${api_parts})
  set(file ${CMAKE_CURRENT_SOURCE_DIR}/core/api/${part}.lua)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${file})
  file(READ ${file} text)
  string(APPEND ADAM_API "${text}")
endforeach()
configure_file(core/api.hpp.in api.hpp @ONLY)

if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()

function(adam_library name)
  add_library(${name} STATIC ${ARGN})
  target_compile_features(${name} PUBLIC cxx_std_20)
  target_include_directories(${name} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
endfunction()

adam_library(adam_core core/json.cpp core/lua.cpp core/game.cpp)
target_include_directories(adam_core
  PUBLIC ${JSON_INCLUDE} ${LUA_INCLUDE_DIR}
  PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(adam_core PUBLIC ${JSON_LIB} PRIVATE ${LUA_LIBRARIES})

if(ADAM_BOX2D)
  enable_language(C)
  include(FetchContent)
  FetchContent_Declare(box2d
    URL https://codeload.github.com/erincatto/box2d/tar.gz/refs/tags/v3.1.1
    URL_HASH SHA256=fb6ef914b50f4312d7d921a600eabc12318bb3c55a0b8c0b90608fa4488ef2e4)
  FetchContent_MakeAvailable(box2d)
  target_sources(adam_core PRIVATE physics/box2d.cpp)
  target_compile_definitions(adam_core PRIVATE ADAM_BOX2D)
  target_link_libraries(adam_core PRIVATE box2d)
endif()

adam_library(adam_audio audio/mixer.cpp audio/synth.cpp audio/scene_audio.cpp)
target_link_libraries(adam_audio PUBLIC adam_core SDL3::SDL3)

# Comum ao 2D e ao 3D: entrada e protocolo do agente.
adam_library(adam_runtime input/input.cpp runtime/agent.cpp)
target_link_libraries(adam_runtime PUBLIC adam_core SDL3::SDL3)

# Texto, imagens e formas, comuns ao draw.lua 2D e ao HUD 3D.
find_package(SDL3_ttf 3.2 CONFIG REQUIRED)
set(font_dir ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts)
set(font_header ${CMAKE_CURRENT_BINARY_DIR}/embedded_fonts.hpp)
add_custom_command(OUTPUT ${font_header}
  COMMAND ${CMAKE_COMMAND} -DSOURCE=${font_dir} -DOUTPUT=${font_header}
    -P ${font_dir}/embed.cmake
  DEPENDS ${font_dir}/embed.cmake ${font_dir}/NotoSans-Regular.ttf
    ${font_dir}/NotoSans-Bold.ttf ${font_dir}/Arrows.ttf)
adam_library(adam_draw assets/image.cpp text/fonts.cpp ${font_header}
  render2d/shapes.cpp render2d/toolkit.cpp)
target_include_directories(adam_draw PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(adam_draw PUBLIC adam_core SDL3::SDL3
  SDL3_ttf::SDL3_ttf PRIVATE ${LUA_LIBRARIES})

adam_library(adam_render2d
  render2d/painter.cpp render2d/canvas.cpp render2d/commands.cpp
  render2d/view.cpp render2d/inspector.cpp)
target_link_libraries(adam_render2d PUBLIC adam_core adam_audio adam_draw
  SDL3::SDL3
  PRIVATE ${LUA_LIBRARIES})

add_executable(adam apps/adam/main.cpp apps/adam/player.cpp)
target_link_libraries(adam PRIVATE adam_runtime adam_render2d spdlog::spdlog)

if(ADAM_3D)
  include(FetchContent)
  find_package(OpenGL REQUIRED)
  set(GLM_BUILD_LIBRARY OFF CACHE BOOL "")
  FetchContent_Declare(glm URL https://codeload.github.com/g-truc/glm/tar.gz/refs/tags/1.0.1
    URL_HASH SHA256=9f3174561fd26904b23f0db5e560971cbf9b3cbda0b280f04d5c379d03bf234c)
  foreach(opt GENERATE_DEBUG_SYMBOLS OVERRIDE_CXX_FLAGS INTERPROCEDURAL_OPTIMIZATION ENABLE_ALL_WARNINGS ENABLE_INSTALL DEBUG_RENDERER_IN_DEBUG_AND_RELEASE PROFILER_IN_DEBUG_AND_RELEASE)
    set(${opt} OFF CACHE BOOL "")
  endforeach()
  FetchContent_Declare(joltphysics URL https://codeload.github.com/jrouwe/JoltPhysics/tar.gz/refs/tags/v5.3.0
    URL_HASH SHA256=e7f9621e480646c434150e1fbe3a9410f4ec4b04ffe54791e0678326b741b918
    SOURCE_SUBDIR Build)
  FetchContent_MakeAvailable(glm joltphysics)

  adam_library(adam_physics3d physics/world.cpp)
  target_link_libraries(adam_physics3d PUBLIC glm::glm PRIVATE Jolt)

  # adam3d é a base de um jogo 3D em C++: desenho, modelos e física.
  adam_library(adam3d render3d/display.cpp render3d/texture.cpp assets/model.cpp)
  target_link_libraries(adam3d PUBLIC adam_core adam_audio adam_physics3d
    adam_draw glm::glm SDL3::SDL3 OpenGL::GL)

  # draw.lua 3D.
  adam_library(adam_canvas3d
    render3d/canvas.cpp render3d/arguments.cpp render3d/shapes.cpp
    render3d/geometry.cpp render3d/models.cpp render3d/shaders.cpp render3d/screen.cpp
    render3d/hud.cpp render3d/light.cpp)
  target_link_libraries(adam_canvas3d PUBLIC adam3d PRIVATE ${LUA_LIBRARIES})

  adam_library(adam_editor editor/document.cpp editor/viewport.cpp editor/controls.cpp)
  target_link_libraries(adam_editor PUBLIC adam3d)

  add_executable(studio apps/studio/main.cpp apps/studio/player.cpp apps/studio/stage.cpp)
  target_link_libraries(studio PRIVATE adam_runtime adam_canvas3d adam_editor)
endif()
