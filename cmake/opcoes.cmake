# Opções de compilação da engine inteira, dependências incluídas.
option(ADAM_VERIFICA "Liga as checagens da biblioteca padrão e os asserts" OFF)
option(ADAM_SANITIZE "Compila com AddressSanitizer e UndefinedBehaviorSanitizer" OFF)

# Contas iguais em toda parte: sem juntar multiplicação com soma. O resto do modo preciso
# já é o padrão do Clang; pedi-lo aqui religaria essa junção.
if(MSVC)
  add_compile_options(/clang:-ffp-contract=off /utf-8)
else()
  add_compile_options(-ffp-contract=off)
endif()

if(ADAM_VERIFICA)
  add_compile_definitions(_GLIBCXX_ASSERTIONS)
  string(REPLACE "-DNDEBUG" "" CMAKE_C_FLAGS_RELWITHDEBINFO "${CMAKE_C_FLAGS_RELWITHDEBINFO}")
  string(REPLACE "-DNDEBUG" "" CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO}")
endif()

if(ADAM_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

# Avisos só no nosso código; o das dependências não é nosso para corrigir.
# Campo omitido em .campo = valor é zero, por definição; as structs do Vulkan contam com isso.
add_library(adam_avisos INTERFACE)
if(MSVC)
  target_compile_options(adam_avisos INTERFACE /W4 /WX -Wshadow -Wconversion -Wno-missing-designated-field-initializers)
else()
  target_compile_options(adam_avisos INTERFACE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror
    -Wno-missing-designated-field-initializers)
endif()
