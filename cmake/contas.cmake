# Seno, exponencial e parentes com o mesmo resultado em qualquer sistema. As do sistema mudam no
# último dígito de um para outro, e isso basta para um replay divergir.
# As funções ganham o prefixo adam_, para não se misturarem às do sistema.
# (scalbn, sqrt, floor e outras exatas ficam as do sistema: o resultado delas é um só.)
set(functions sin cos tan asin acos atan atan2 sinh cosh tanh exp log log2 log10 pow)
set(sources e_acos e_asin e_atan2 e_cosh e_exp e_log e_log10 e_log2 e_pow e_sinh s_atan s_cos s_sin s_tan
  s_tanh s_expm1 k_cos k_sin k_tan k_exp k_rem_pio2 e_rem_pio2)
list(TRANSFORM sources REPLACE "(.+)" "${openlibm_SOURCE_DIR}/src/\\1.c")
add_library(adam_contas STATIC ${sources})
target_include_directories(adam_contas PRIVATE ${openlibm_SOURCE_DIR}/include ${openlibm_SOURCE_DIR}/src
  ${openlibm_SOURCE_DIR}/amd64)
foreach(name ${functions} expm1)
  target_compile_definitions(adam_contas PRIVATE ${name}=adam_${name})
endforeach()
# Sem os apelidos para long double, que no Windows apontariam para os nomes sem prefixo.
# (O clang-cl não se diz GNU, e aí a openlibm não define nem a macro que os cria.)
target_compile_options(adam_contas PRIVATE -w
  "-D$<IF:$<BOOL:${MSVC}>,openlibm_weak_reference,__weak_reference>(symbol,alias)=")
# Esta função é "inline", mas usada por outros arquivos. O clang-cl a jogaria fora.
set_source_files_properties(${openlibm_SOURCE_DIR}/src/e_rem_pio2.c PROPERTIES COMPILE_DEFINITIONS "__inline=")
if(ADAM_SANITIZE)
  # Ela desloca números negativos de propósito, e o Clang define o resultado.
  target_compile_options(adam_contas PRIVATE -fno-sanitize=shift)
endif()

# O Luau inteiro passa a usá-las: math.sin, o operador ^ e as contas feitas ao compilar o script.
foreach(target Luau.VM Luau.Compiler)
  target_compile_options(${target} PRIVATE
    "$<IF:$<BOOL:${MSVC}>,/FI${PROJECT_SOURCE_DIR}/cmake/contas_luau.hpp,SHELL:-include ${PROJECT_SOURCE_DIR}/cmake/contas_luau.hpp>")
  target_link_libraries(${target} PRIVATE adam_contas)
endforeach()
