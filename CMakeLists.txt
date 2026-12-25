cmake_minimum_required(VERSION 3.28)
project(Adam VERSION 3.0.0 LANGUAGES C CXX)

if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR CMAKE_CXX_COMPILER_VERSION VERSION_LESS 20)
  message(FATAL_ERROR "A Adam compila com Clang 20 ou mais novo nos dois sistemas. Use: cmake --preset dev")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})

find_program(CCACHE ccache)
if(CCACHE)
  set(CMAKE_C_COMPILER_LAUNCHER ${CCACHE})
  set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE})
endif()

# Valem também para as dependências: por isso vêm antes delas.
include(cmake/opcoes.cmake)
include(cmake/dependencias.cmake)
include(cmake/contas.cmake)
include(cmake/graficos.cmake)
add_subdirectory(src)

enable_testing()
find_package(Python3 3.11 COMPONENTS Interpreter REQUIRED)
add_subdirectory(tests)
