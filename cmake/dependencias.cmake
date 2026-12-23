# Tudo o que a Adam usa, com versão e SHA-256 fixos. A família SDL vem do sistema quando
# ele tem a versão pedida; o resto é sempre baixado, porque a versão muda a simulação.
# Para baixar também a SDL: -DFETCHCONTENT_TRY_FIND_PACKAGE_MODE=NEVER
include(FetchContent)
cmake_policy(SET CMP0135 NEW)
set(BUILD_SHARED_LIBS OFF)

function(adam_options)
  foreach(name ${ARGN})
    set(${name} OFF CACHE BOOL "" FORCE)
  endforeach()
endfunction()

# Lua 5.4 (MIT). Compilado em src/ junto com a engine.
FetchContent_Declare(lua
  URL https://www.lua.org/ftp/lua-5.4.9.tar.gz
  URL_HASH SHA256=2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6)

# nlohmann/json (MIT)
FetchContent_Declare(json
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa)

# Box2D (MIT)
adam_options(BOX2D_SAMPLES BOX2D_BENCHMARKS BOX2D_DOCS BOX2D_UNIT_TESTS BOX2D_VALIDATE)
FetchContent_Declare(box2d
  URL https://github.com/erincatto/box2d/archive/refs/tags/v3.2.0.tar.gz
  URL_HASH SHA256=ffec747b27a2267016f8d0240d658c82d187fb2271fa0f69fcbe53fbc067180d)

# SDL (Zlib)
adam_options(SDL_SHARED SDL_TEST_LIBRARY SDL_TESTS SDL_EXAMPLES SDL_INSTALL)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3
  URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
  URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
  FIND_PACKAGE_ARGS 3.4 CONFIG)

# SDL_ttf (Zlib), com FreeType (FTL) baixado se o sistema não tiver
adam_options(SDLTTF_SAMPLES SDLTTF_INSTALL SDLTTF_HARFBUZZ SDLTTF_PLUTOSVG SDLTTF_VENDORED)
FetchContent_Declare(SDL3_ttf
  URL https://github.com/libsdl-org/SDL_ttf/releases/download/release-3.2.2/SDL3_ttf-3.2.2.tar.gz
  URL_HASH SHA256=63547d58d0185c833213885b635a2c0548201cc8f301e6587c0be1a67e1e045d
  FIND_PACKAGE_ARGS 3.2 CONFIG)

# SDL_mixer (Zlib): só os decodificadores que vêm no próprio código (WAV, OGG, MP3, FLAC)
adam_options(SDLMIXER_TESTS SDLMIXER_EXAMPLES SDLMIXER_INSTALL SDLMIXER_VENDORED
  SDLMIXER_FLAC_LIBFLAC SDLMIXER_GME SDLMIXER_MOD SDLMIXER_MP3_MPG123 SDLMIXER_MIDI
  SDLMIXER_OPUS SDLMIXER_VORBIS_VORBISFILE SDLMIXER_WAVPACK SDLMIXER_AIFF SDLMIXER_VOC
  SDLMIXER_AU)
FetchContent_Declare(SDL3_mixer
  URL https://github.com/libsdl-org/SDL_mixer/releases/download/release-3.2.6/SDL3_mixer-3.2.6.tar.gz
  URL_HASH SHA256=21ae2d101350e0aae075383c01a51aa5a66f18bf87181fd83df1707926b50569
  FIND_PACKAGE_ARGS 3.2 CONFIG)

FetchContent_MakeAvailable(lua json box2d SDL3)
if(NOT SDL3_FOUND)
  # A SDL_ttf procura a FreeType por find_package; sem uma no sistema, usa esta.
  adam_options(FT_REQUIRE_ZLIB FT_REQUIRE_PNG FT_REQUIRE_BZIP2 FT_REQUIRE_HARFBUZZ FT_REQUIRE_BROTLI)
  foreach(name ZLIB PNG BZIP2 HARFBUZZ BROTLI)
    set(FT_DISABLE_${name} ON CACHE BOOL "" FORCE)
  endforeach()
  set(SKIP_INSTALL_ALL ON)
  FetchContent_Declare(Freetype
    URL https://github.com/freetype/freetype/archive/refs/tags/VER-2-13-3.tar.gz
    URL_HASH SHA256=bc5c898e4756d373e0d991bab053036c5eb2aa7c0d5c67e8662ddc6da40c4103
    OVERRIDE_FIND_PACKAGE)
  FetchContent_MakeAvailable(Freetype)
  if(NOT TARGET Freetype::Freetype)
    add_library(Freetype::Freetype ALIAS freetype)
  endif()
endif()
FetchContent_MakeAvailable(SDL3_ttf SDL3_mixer)
