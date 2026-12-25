function(adam_test nome arquivo)
  add_test(NAME ${nome} COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/${arquivo} ${ARGN})
  set_tests_properties(${nome} PROPERTIES ENVIRONMENT "PYTHONUTF8=1;PYTHONDONTWRITEBYTECODE=1")
endfunction()

adam_test(regras regras.py)
adam_test(links links.py)
adam_test(programa programa.py $<TARGET_FILE:adam> ${PROJECT_VERSION})

add_executable(unidade unidade/main.cpp unidade/error.cpp)
target_include_directories(unidade SYSTEM PRIVATE ${doctest_SOURCE_DIR}/doctest)
target_link_libraries(unidade PRIVATE adam_base adam_avisos)
add_test(NAME unidade COMMAND unidade)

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
