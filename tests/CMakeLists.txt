# Caixa-preta em Python contra o executável, e o que sobra em C++.
function(adam_test name script)
  add_test(NAME ${name} COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/${script} ${ARGN}
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
  set_tests_properties(${name} PROPERTIES TIMEOUT 300 ENVIRONMENT PYTHONUTF8=1 SKIP_RETURN_CODE 77)
endfunction()

foreach(name partida regras api movimento luta arte fisica som desenho efeitos fases opcoes)
  adam_test(${name} ${name}.py $<TARGET_FILE:adam>)
endforeach()
adam_test(palco palco.py $<TARGET_FILE:adam>)
set_tests_properties(palco PROPERTIES TIMEOUT 900) # num Vulkan por software leva minutos
file(GLOB templates RELATIVE ${PROJECT_SOURCE_DIR}/templates ${PROJECT_SOURCE_DIR}/templates/*)
foreach(template ${templates})
  adam_test(modelo_${template} modelos.py $<TARGET_FILE:adam> ${template})
endforeach()
adam_test(pacote pacote.py $<TARGET_FILE:adam>)
adam_test(links links.py)
find_program(ADAM_FFMPEG ffmpeg)
if(ADAM_FFMPEG)
  adam_test(asset asset.py)
endif()

add_executable(unidade unidade.cpp)
target_link_libraries(unidade PRIVATE adam_media)
if(MINGW)
  target_link_options(unidade PRIVATE -static)
endif()
add_test(NAME unidade COMMAND unidade)
