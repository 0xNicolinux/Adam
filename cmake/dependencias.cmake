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

FetchContent_MakeAvailable(doctest luau json)
