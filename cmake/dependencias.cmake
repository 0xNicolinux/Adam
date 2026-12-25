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

FetchContent_MakeAvailable(doctest)
