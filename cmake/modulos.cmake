# adam_modulo(nome arquivos... DEPENDE módulos... USA bibliotecas...) cria a biblioteca adam_<nome>.
# As dependências permitidas estão em camadas.toml.
function(adam_modulo nome)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "DEPENDE;USA")
  list(TRANSFORM arg_UNPARSED_ARGUMENTS PREPEND ${nome}/)
  add_library(adam_${nome} STATIC ${arg_UNPARSED_ARGUMENTS})
  target_include_directories(adam_${nome} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
  list(TRANSFORM arg_DEPENDE PREPEND adam_)
  target_link_libraries(adam_${nome} PUBLIC ${arg_DEPENDE} PRIVATE adam_avisos ${arg_USA})
endfunction()

# adam_programa(nome arquivo módulo) cria um executável a partir de um módulo.
function(adam_programa nome arquivo modulo)
  add_executable(${nome} ${arquivo})
  if(WIN32)
    # Faz o Windows entregar os argumentos em UTF-8: sem isso, pasta com acento não abre.
    target_sources(${nome} PRIVATE ${PROJECT_SOURCE_DIR}/cmake/utf8.manifest)
  endif()
  target_link_libraries(${nome} PRIVATE adam_${modulo} adam_avisos)
endfunction()
