function(adam_test nome arquivo)
  add_test(NAME ${nome} COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/${arquivo} ${ARGN})
  set_tests_properties(${nome} PROPERTIES ENVIRONMENT "PYTHONUTF8=1;PYTHONDONTWRITEBYTECODE=1")
endfunction()

adam_test(regras regras.py)
adam_test(links links.py)
adam_test(programa programa.py $<TARGET_FILE:adam> ${PROJECT_VERSION})

# Com os sanitizers cada processo é bem mais lento: uma foto a cada 40 quadros. O modo dev faz todas.
adam_test(estado estado.py $<TARGET_FILE:adam> $<IF:$<BOOL:${ADAM_SANITIZE}>,40,1>)
adam_test(fisica fisica.py $<TARGET_FILE:adam> $<IF:$<BOOL:${ADAM_SANITIZE}>,60,1>)
adam_test(onda onda.py $<TARGET_FILE:adam> $<IF:$<BOOL:${ADAM_SANITIZE}>,80,1>)

# Precisa de um driver Vulkan e da validação. O Windows do GitHub não tem nenhum dos dois.
if(NOT WIN32)
  adam_test(imagem imagem.py $<TARGET_FILE:adam>)
endif()

include_directories(${CMAKE_CURRENT_SOURCE_DIR})
add_executable(unidade unidade/main.cpp unidade/error.cpp unidade/math.cpp
  unidade/render.cpp unidade/wave.cpp unidade/world.cpp)
target_include_directories(unidade SYSTEM PRIVATE ${doctest_SOURCE_DIR}/doctest)
target_link_libraries(unidade PRIVATE adam_render adam_avisos)
# Sem isto, o doctest não sabe mostrar std::string_view com a biblioteca da Microsoft.
target_compile_definitions(unidade PRIVATE DOCTEST_CONFIG_USE_STD_HEADERS)
add_test(NAME unidade COMMAND unidade)

add_executable(medida_estado EXCLUDE_FROM_ALL medidas/estado.cpp)
target_link_libraries(medida_estado PRIVATE adam_jogo adam_avisos)

# Cada leitor de arquivo recebe entradas estragadas. O sorteio é fixo, para a falha se repetir.
if(ADAM_SANITIZE)
  foreach(reader photo_reader:estado tape_reader:jogo png_reader:base)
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
