cmake_minimum_required(VERSION 3.24)
project(Adam VERSION 2.0.0 LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# tools/ procura o executável na raiz da pasta de build.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})

include(cmake/dependencias.cmake)
add_subdirectory(src)

enable_testing()
find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_subdirectory(tests)
