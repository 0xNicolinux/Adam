# Os módulos da engine. O que cada um pode enxergar está em camadas.toml.
include(${PROJECT_SOURCE_DIR}/cmake/modulos.cmake)

adam_modulo(base error.cpp)
target_compile_definitions(adam_base PUBLIC ADAM_VERSION="${PROJECT_VERSION}")
adam_modulo(app options.cpp DEPENDE base)

adam_programa(adam app/main.cpp app)
