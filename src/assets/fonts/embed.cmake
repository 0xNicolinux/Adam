# Gera embedded_fonts.hpp com as fontes padrão, para o binário não depender
# de caminhos. Uso: cmake -DSOURCE=<pasta> -DOUTPUT=<arquivo> -P embed.cmake
set(text "#pragma once\n// Gerado. Noto Sans, SIL OFL 1.1 (src/assets/fonts/OFL.txt).\n")
foreach(pair "sans=NotoSans-Regular.ttf" "bold=NotoSans-Bold.ttf" "arrows=Arrows.ttf")
  string(REPLACE "=" ";" pair "${pair}")
  list(GET pair 0 name)
  list(GET pair 1 file)
  file(READ ${SOURCE}/${file} hex HEX)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
  string(APPEND text "static const unsigned char ${name}[] = {${bytes}};\n")
endforeach()
file(WRITE ${OUTPUT} "${text}")
