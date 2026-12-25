# Os módulos da engine. O que cada um pode enxergar está em camadas.toml.
include(${PROJECT_SOURCE_DIR}/cmake/modulos.cmake)

adam_modulo(base error.cpp math.cpp png_reader.cpp png_writer.cpp USA adam_contas adam_png)
target_compile_definitions(adam_base PUBLIC ADAM_VERSION="${PROJECT_VERSION}")
adam_modulo(estado schema.cpp visual.cpp world.cpp wave.cpp photo_writer.cpp photo_reader.cpp DEPENDE base)
adam_modulo(script vm.cpp components.cpp tables.cpp entity_api.cpp wave_api.cpp script.cpp
  DEPENDE base estado USA Luau.VM Luau.Compiler)
adam_modulo(fisica components.cpp rows.cpp rotation.cpp jolt_world.cpp build.cpp physics.cpp
  DEPENDE base estado USA Jolt)
adam_modulo(jogo game.cpp tape_reader.cpp
  DEPENDE base estado script fisica USA nlohmann_json::nlohmann_json)
adam_modulo(plataforma window.cpp DEPENDE base USA SDL3::SDL3-static)
adam_modulo(gpu device.cpp barriers.cpp frame.cpp commands.cpp pipeline.cpp swapchain.cpp gpu.cpp
  DEPENDE base plataforma USA adam_vulkan)
adam_modulo(render frame_data.cpp matrix.cpp scene.cpp models.cpp lights.cpp renderer.cpp timeline.cpp shrink.cpp
  passes/shadows.cpp passes/surfaces.cpp passes/tones.cpp passes/temporal.cpp
  passes/sky.cpp passes/water.cpp water.cpp DEPENDE base estado gpu)
adam_shaders(adam_render ${CMAKE_CURRENT_SOURCE_DIR}/render/shaders)
adam_modulo(app options.cpp files.cpp session.cpp picture.cpp headless.cpp play.cpp
  DEPENDE base estado jogo plataforma gpu render)

adam_programa(adam app/main.cpp app)
