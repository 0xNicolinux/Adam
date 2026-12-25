# Os módulos da engine. O que cada um pode enxergar está em camadas.toml.
include(${PROJECT_SOURCE_DIR}/cmake/modulos.cmake)

adam_modulo(base error.cpp math.cpp USA adam_contas)
target_compile_definitions(adam_base PUBLIC ADAM_VERSION="${PROJECT_VERSION}")
adam_modulo(estado schema.cpp world.cpp photo_writer.cpp photo_reader.cpp DEPENDE base)
adam_modulo(script vm.cpp components.cpp entity_api.cpp script.cpp
  DEPENDE base estado USA Luau.VM Luau.Compiler)
adam_modulo(fisica components.cpp rows.cpp rotation.cpp jolt_world.cpp build.cpp physics.cpp
  DEPENDE base estado USA Jolt)
adam_modulo(jogo game.cpp tape_reader.cpp
  DEPENDE base estado script fisica USA nlohmann_json::nlohmann_json)
adam_modulo(app options.cpp headless.cpp DEPENDE base estado jogo)

adam_programa(adam app/main.cpp app)
