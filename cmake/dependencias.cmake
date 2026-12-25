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

FetchContent_MakeAvailable(doctest luau json openlibm jolt)
