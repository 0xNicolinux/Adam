cmake_minimum_required(VERSION 3.22)
project(Adam VERSION 0.5.0 LANGUAGES CXX)

option(ADAM_3D "Compila o runtime 3D (studio), com OpenGL, GLM e Jolt" OFF)
option(ADAM_BOX2D "Enable Box2D rectangle simulation" OFF)

# tools/ espera os executáveis na raiz da pasta de build.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})

find_package(SDL3 3.4 CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(Lua 5.4 REQUIRED)
find_path(JSON_INCLUDE json/json.h PATH_SUFFIXES jsoncpp REQUIRED)
find_library(JSON_LIB NAMES jsoncpp REQUIRED)

add_subdirectory(src)

enable_testing()
find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_subdirectory(tests)

# Jogos ficam fora do repositório. A engine não depende desta pasta.
if(EXISTS ${PROJECT_SOURCE_DIR}/games/CMakeLists.txt)
  add_subdirectory(games)
endif()
