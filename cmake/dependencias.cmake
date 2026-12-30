# Tudo o que a Adam usa, com versão e SHA-256 fixos, compilado do código com as nossas opções.
# Cada uma tem uma ficha em docs/decisoes/dep-<nome>.md; scripts/regras.py confere.
include(FetchContent)
set(BUILD_SHARED_LIBS OFF)

# SOURCE_SUBDIR sem CMakeLists: só o cabeçalho interessa.
FetchContent_Declare(doctest
  URL https://github.com/doctest/doctest/archive/refs/tags/v2.5.3.tar.gz
  URL_HASH SHA256=174ebc4e769928959614789c5b4e9c3d0a0f81a62bb608756b127bfebfb21331
  SOURCE_SUBDIR doctest
  SYSTEM)

FetchContent_Declare(luau
  URL https://github.com/luau-lang/luau/archive/refs/tags/0.751.tar.gz
  URL_HASH SHA256=d3646b335c301c2a178ebf4569d4e850941a98ae0a48c53e23d60ce002302112
  EXCLUDE_FROM_ALL
  SYSTEM)
set(LUAU_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(LUAU_BUILD_TESTS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(json
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
  SYSTEM)

# Só alguns arquivos dela, compilados por contas.cmake.
FetchContent_Declare(openlibm
  URL https://github.com/JuliaMath/openlibm/archive/refs/tags/v0.8.8.tar.gz
  URL_HASH SHA256=721bab18ff37160fd9e903eb211ff26fdee38c3d0041d556b07d76089c435d17
  SOURCE_SUBDIR include
  SYSTEM)

FetchContent_Declare(jolt
  URL https://github.com/jrouwe/JoltPhysics/archive/refs/tags/v5.7.0.tar.gz
  URL_HASH SHA256=9a0a405f2375dc4bd9f72486c56e1cbc7794c6a62e42fc48fadea45dfc93dacc
  SOURCE_SUBDIR Build
  EXCLUDE_FROM_ALL
  SYSTEM)
set(CROSS_PLATFORM_DETERMINISTIC ON CACHE BOOL "" FORCE)
# As opções de compilação são as nossas. Sem AVX, para o jogo abrir em qualquer PC de 64 bits
# dos últimos quinze anos; nesse modo o resultado é o mesmo com ou sem ele.
foreach(name OVERRIDE_CXX_FLAGS INTERPROCEDURAL_OPTIMIZATION GENERATE_DEBUG_SYMBOLS ENABLE_ALL_WARNINGS
    ENABLE_INSTALL ENABLE_OBJECT_STREAM DEBUG_RENDERER_IN_DEBUG_AND_RELEASE PROFILER_IN_DEBUG_AND_RELEASE
    FLOATING_POINT_EXCEPTIONS_ENABLED USE_AVX USE_AVX2 USE_LZCNT USE_TZCNT USE_F16C USE_FMADD
    JPH_USE_DX12 JPH_USE_VK JPH_USE_MTL JPH_USE_CPU_COMPUTE)
  set(${name} OFF CACHE BOOL "" FORCE)
endforeach()
set(CPP_EXCEPTIONS_ENABLED ON CACHE BOOL "" FORCE)
set(CPP_RTTI_ENABLED ON CACHE BOOL "" FORCE)

FetchContent_Declare(sdl
  URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
  URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
  EXCLUDE_FROM_ALL
  SYSTEM)
# Só janela e entrada: o som e o desenho são nossos.
foreach(name SHARED RENDER GPU CAMERA AUDIO TEST_LIBRARY INSTALL OPENGL OPENGLES)
  set(SDL_${name} OFF CACHE BOOL "" FORCE)
endforeach()
set(SDL_STATIC ON CACHE BOOL "" FORCE)

# As quatro peças do Vulkan. graficos.cmake compila o que elas têm de código.
FetchContent_Declare(vulkan_headers
  URL https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/vulkan-sdk-1.4.350.1.tar.gz
  URL_HASH SHA256=6d1bb65e49520344cc0a48af3dc02e993781efff14c7ebdcb8ae9fa23ddf7e83
  SOURCE_SUBDIR include
  SYSTEM)
FetchContent_Declare(volk
  URL https://github.com/zeux/volk/archive/refs/tags/1.4.350.tar.gz
  URL_HASH SHA256=e47c6efe5294bb03729a976b385864bba5daf46ec60f0bdea11e1d1446345f9a
  SOURCE_SUBDIR test
  SYSTEM)
FetchContent_Declare(vma
  URL https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator/archive/refs/tags/v3.5.0.tar.gz
  URL_HASH SHA256=c5f3db848fca9cb9726b41f256cc3007773321fa92a86d1e0902e66474e8a9e3
  SOURCE_SUBDIR include
  SYSTEM)
FetchContent_Declare(vkbootstrap
  URL https://github.com/charles-lunarg/vk-bootstrap/archive/refs/tags/v1.4.350.tar.gz
  URL_HASH SHA256=848637567c472ee334ea7b694e82c5c9f8966c9a8fa8e687a985223cae2c0c1e
  SOURCE_SUBDIR src
  SYSTEM)

FetchContent_Declare(lodepng
  URL https://github.com/lvandeve/lodepng/archive/e0ef5da96da641549292b5087f085d358c62f3bf.tar.gz
  URL_HASH SHA256=752dcf98805141a75786d4ce9721079b50a29ebdc62aaa3899797483f37360b9
  SOURCE_SUBDIR examples
  SYSTEM)

FetchContent_Declare(miniaudio
  URL https://github.com/mackron/miniaudio/archive/refs/tags/0.11.26.tar.gz
  URL_HASH SHA256=838ba55a21c9142adf7b76bdc4351e5cd8b7ae128f46b25ec25f94ae9969c600
  SOURCE_SUBDIR data
  SYSTEM)

# Só o RmlUi usa a FreeType. Sem as peças opcionais dela, que puxariam bibliotecas do sistema.
FetchContent_Declare(freetype
  URL https://github.com/freetype/freetype/archive/refs/tags/VER-2-14-1.tar.gz  # 2.14.1
  URL_HASH SHA256=44bd69d1f0750603410cfd4f26f1c5523c5a3a087a2dfa8639b757dc7c6677be
  EXCLUDE_FROM_ALL
  SYSTEM)
foreach(name ZLIB BZIP2 PNG HARFBUZZ BROTLI)
  set(FT_DISABLE_${name} ON CACHE BOOL "" FORCE)
endforeach()
FetchContent_Declare(rmlui
  URL https://github.com/mikke89/RmlUi/archive/refs/tags/6.3.tar.gz
  URL_HASH SHA256=d977298bb6147610e5984d5db85ddf284020d655a8713913f6982074f1dbdede
  PATCH_COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_LIST_DIR}/remendo_rmlui.cmake
  EXCLUDE_FROM_ALL
  SYSTEM)
set(RMLUI_PRECOMPILED_HEADERS OFF CACHE BOOL "" FORCE)
set(RMLUI_COMPILER_OPTIONS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(meshoptimizer
  URL https://github.com/zeux/meshoptimizer/archive/refs/tags/v1.3.tar.gz
  URL_HASH SHA256=ca4f47d451201593904b9e3067fa54b65db94bc34ab5173864950862b748a145
  EXCLUDE_FROM_ALL
  SYSTEM)

FetchContent_Declare(bc7enc
  URL https://github.com/richgel999/bc7enc_rdo/archive/b9438627eef73a1157e84201b6fa6eb2ffd6d9f0.tar.gz
  URL_HASH SHA256=bbb33d1dbb6178a3a2c044956c3cc0b8ea9fc2f2903824379dd86f87d53b64c6
  SOURCE_SUBDIR nenhuma
  SYSTEM)

# O compilador de shaders vem pronto: só roda aqui, ao compilar, e não entra no executável.
if(WIN32)
  FetchContent_Declare(slang
    URL https://github.com/shader-slang/slang/releases/download/v2026.24.2/slang-2026.24.2-windows-x86_64.zip
    URL_HASH SHA256=fb138ece3d9d67ecd34006a19cd08e60e089e3bbe2fab6949f6ae7f09bada757
    SOURCE_SUBDIR include)
else()
  FetchContent_Declare(slang
    URL https://github.com/shader-slang/slang/releases/download/v2026.24.2/slang-2026.24.2-linux-x86_64-glibc-2.27.tar.gz
    URL_HASH SHA256=350ed550bc6f6628b76165aa68159deca4345a22ec68abfed328f7f3739fbe92
    SOURCE_SUBDIR include)
endif()

FetchContent_MakeAvailable(doctest luau json openlibm jolt sdl vulkan_headers volk vma vkbootstrap lodepng miniaudio slang meshoptimizer bc7enc
  freetype)
add_library(Freetype::Freetype ALIAS freetype)
FetchContent_MakeAvailable(rmlui)
