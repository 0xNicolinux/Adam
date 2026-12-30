function(adam_test nome arquivo)
  add_test(NAME ${nome} COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/${arquivo} ${ARGN})
  set_tests_properties(${nome} PROPERTIES ENVIRONMENT "PYTHONUTF8=1;PYTHONDONTWRITEBYTECODE=1")
endfunction()

# O mesmo, em fatias que podem rodar ao mesmo tempo.
function(adam_test_em_partes quantas nome arquivo)
  math(EXPR ultima "${quantas} - 1")
  foreach(parte RANGE ${ultima})
    adam_test(${nome}_${parte} parte.py ${parte} ${quantas} ${CMAKE_CURRENT_SOURCE_DIR}/${arquivo} ${ARGN})
  endforeach()
endfunction()

adam_test(regras regras.py)
adam_test(links links.py)
adam_test(referencia referencia.py)
adam_test(aseprite aseprite.py $<TARGET_FILE:adam> $<IF:$<BOOL:${WIN32}>,nada,imagens>)
adam_test(guia guia.py $<TARGET_FILE:adam> $<IF:$<BOOL:${WIN32}>,nada,imagens>)
adam_test(programa programa.py $<TARGET_FILE:adam> ${PROJECT_VERSION})
adam_test(agente agente.py $<TARGET_FILE:adam> $<IF:$<BOOL:${WIN32}>,nada,imagens>)

# O driver de vídeo deixa memória para trás ao fechar. Quem abre a placa não confere vazamento; os outros, sim.
set_property(TEST aseprite guia agente APPEND PROPERTY ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0")

# Com os sanitizers cada processo é bem mais lento: uma foto a cada 40 quadros. O modo dev faz todas.
adam_test_em_partes(3 estado estado.py $<TARGET_FILE:adam> $<IF:$<BOOL:${ADAM_SANITIZE}>,40,1>)
adam_test_em_partes(5 fisica fisica.py $<TARGET_FILE:adam> $<IF:$<BOOL:${ADAM_SANITIZE}>,60,1>)
adam_test(cena cena.py $<TARGET_FILE:adam> 1)
adam_test(regras_do_jogo regras_do_jogo.py $<TARGET_FILE:adam> 1)
adam_test(cameras cameras.py $<TARGET_FILE:adam> 1)
adam_test(caminhos caminhos.py $<TARGET_FILE:adam> 1)
adam_test(atores atores.py $<TARGET_FILE:adam> 1)
adam_test(blocos blocos.py $<TARGET_FILE:adam> 1)
adam_test(terreno terreno.py $<TARGET_FILE:adam> 1)
adam_test(escavar escavar.py $<TARGET_FILE:adam> 1)
adam_test(corpos corpos.py $<TARGET_FILE:adam> 1)
adam_test(boiar boiar.py $<TARGET_FILE:adam> 1)
adam_test(personagem personagem.py $<TARGET_FILE:adam> 1)
adam_test(som som.py $<TARGET_FILE:adam>)
adam_test(onda onda.py $<TARGET_FILE:adam> $<IF:$<BOOL:${ADAM_SANITIZE}>,80,1>)

# Precisa de um driver Vulkan e da validação. O Windows do GitHub não tem nenhum dos dois.
if(NOT WIN32)
  adam_test_em_partes(4 imagem imagem.py $<TARGET_FILE:adam>)
  adam_test(luz luz.py $<TARGET_FILE:adam>)
  adam_test(reflexos reflexos.py $<TARGET_FILE:adam>)
  adam_test(neblina neblina.py $<TARGET_FILE:adam>)
  adam_test(particulas particulas.py $<TARGET_FILE:adam>)
  adam_test(marcas marcas.py $<TARGET_FILE:adam>)
  adam_test(agua agua.py $<TARGET_FILE:adam>)
  adam_test(sombreadores sombreadores.py $<TARGET_FILE:adam>)
  adam_test(mundo mundo.py $<TARGET_FILE:adam>)
  adam_test_em_partes(4 recarga recarga.py $<TARGET_FILE:adam>)
  add_executable(controle controle.cpp)
  target_link_libraries(controle PRIVATE adam_app adam_avisos SDL3::SDL3-static)
  adam_test(menu menu.py $<TARGET_FILE:controle>)
  adam_test(abertura abertura.py $<TARGET_FILE:adam> $<TARGET_FILE:controle>)
endif()

include_directories(${CMAKE_CURRENT_SOURCE_DIR})
add_executable(unidade unidade/main.cpp unidade/block_model.cpp unidade/buttons.cpp unidade/controls.cpp unidade/error.cpp unidade/math.cpp unidade/mentions.cpp unidade/mixer.cpp unidade/pacer.cpp unidade/icon.cpp unidade/light.cpp unidade/figure.cpp
  unidade/render.cpp unidade/shader_words.cpp unidade/stock.cpp unidade/strands.cpp unidade/translator.cpp unidade/wave.cpp unidade/world.cpp)
target_include_directories(unidade SYSTEM PRIVATE ${doctest_SOURCE_DIR}/doctest)
target_link_libraries(unidade PRIVATE adam_app adam_interface adam_render adam_jogo adam_animacao adam_plataforma adam_som adam_avisos SDL3::SDL3-static)
# Sem isto, o doctest não sabe mostrar std::string_view com a biblioteca da Microsoft.
target_compile_definitions(unidade PRIVATE DOCTEST_CONFIG_USE_STD_HEADERS)
add_test(NAME unidade COMMAND unidade)

# O analisador do Luau confere os tipos que a Adam escreve para o editor. Só entra aqui, nunca no executável.
add_executable(confere_tipos confere_tipos.cpp)
target_link_libraries(confere_tipos PRIVATE Luau.Analysis)
adam_test(tipos tipos.py $<TARGET_FILE:adam> $<TARGET_FILE:confere_tipos>)

add_executable(medida_estado EXCLUDE_FROM_ALL medidas/estado.cpp)
target_link_libraries(medida_estado PRIVATE adam_jogo adam_avisos)
add_executable(medida_passagem EXCLUDE_FROM_ALL medidas/passagem.cpp)
target_link_libraries(medida_passagem PRIVATE adam_app adam_avisos)

# Cada leitor de arquivo recebe entradas estragadas. O sorteio é fixo, para a falha se repetir.
if(ADAM_SANITIZE)
  foreach(reader photo_reader:estado tape_reader:jogo player_reader:jogo png_reader:base model_reader:jogo sound_reader:som memory_reader:jogo)
    string(REPLACE ":" ";" reader ${reader})
    list(GET reader 0 name)
    list(GET reader 1 module)
    add_executable(fuzz_${name} fuzz/${name}.cpp)
    target_link_libraries(fuzz_${name} PRIVATE adam_${module} adam_avisos)
    target_link_options(fuzz_${name} PRIVATE -fsanitize=fuzzer)
    add_test(NAME fuzz_${name} COMMAND fuzz_${name} -seed=1 -runs=100000 -max_len=600 -max_total_time=30)
  endforeach()
endif()

# Erros plantados: cada barreira precisa reprovar o seu, com a mensagem certa.
add_library(plantado_aviso OBJECT EXCLUDE_FROM_ALL plantado/aviso.cpp)
target_link_libraries(plantado_aviso PRIVATE adam_avisos)
add_test(NAME plantado_aviso COMMAND ${CMAKE_COMMAND} --build ${PROJECT_BINARY_DIR} --target plantado_aviso)
set_tests_properties(plantado_aviso PROPERTIES PASS_REGULAR_EXPRESSION "-Wunused-variable" RUN_SERIAL ON)

find_program(CLANG_TIDY clang-tidy)
if(CLANG_TIDY)
  add_test(NAME plantado_funcao COMMAND ${CLANG_TIDY} --quiet ${CMAKE_CURRENT_SOURCE_DIR}/plantado/funcao.cpp --)
  set_tests_properties(plantado_funcao PROPERTIES PASS_REGULAR_EXPRESSION "readability-function-size")
endif()

if(ADAM_SANITIZE)
  add_executable(plantado_memoria plantado/memoria.cpp)
  add_test(NAME plantado_memoria COMMAND plantado_memoria)
  set_tests_properties(plantado_memoria PROPERTIES PASS_REGULAR_EXPRESSION "heap-buffer-overflow")
endif()
