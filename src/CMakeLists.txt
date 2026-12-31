# Os módulos da engine. O que cada um pode enxergar está em camadas.toml.
include(${PROJECT_SOURCE_DIR}/cmake/modulos.cmake)

adam_modulo(base compiled.cpp meter.cpp workers.cpp error.cpp math.cpp hdr.cpp png_reader.cpp png_writer.cpp USA adam_contas adam_png)
target_compile_definitions(adam_base PUBLIC ADAM_VERSION="${PROJECT_VERSION}")
adam_modulo(estado space.cpp spark.cpp family.cpp block_map.cpp schema.cpp visual.cpp services.cpp world.cpp swell.cpp wave.cpp pool.cpp waters.cpp photo_writer.cpp photo_reader.cpp DEPENDE base)
adam_modulo(script vm.cpp components.cpp tables.cpp scene_table.cpp moves_table.cpp map_table.cpp terrain_table.cpp scene_api.cpp carve_api.cpp entity_api.cpp wave_api.cpp physics_api.cpp sound_api.cpp timer_api.cpp module_api.cpp script.cpp
  DEPENDE base estado USA Luau.VM Luau.Compiler)
adam_modulo(fisica components.cpp rows.cpp rotation.cpp shapes.cpp pairs.cpp jolt_world.cpp memory_reader.cpp build.cpp walkers.cpp search.cpp floors.cpp floating.cpp volumes.cpp wakes.cpp flights.cpp ways.cpp physics.cpp
  DEPENDE base estado USA Jolt)
adam_modulo(animacao pose.cpp strands.cpp DEPENDE base estado)
adam_modulo(jogo game.cpp captions.cpp cameras.cpp travels.cpp actors.cpp limbs.cpp rising.cpp room.cpp footing.cpp holding.cpp ferries.cpp hit_pause.cpp compile.cpp scenes.cpp controls.cpp player_reader.cpp player_writer.cpp places.cpp agent.cpp tape_reader.cpp glb.cpp model_reader.cpp tile_sheet.cpp block_model.cpp sprite_model.cpp relief.cpp bores.cpp terrain_model.cpp chunk_name.cpp carvings.cpp library.cpp figures.cpp sparks.cpp
  DEPENDE base estado script fisica animacao USA nlohmann_json::nlohmann_json)
adam_modulo(som sound_reader.cpp sound_writer.cpp echo.cpp mixer.cpp sound.cpp DEPENDE base estado USA adam_miniaudio)
adam_modulo(plataforma window.cpp buttons.cpp program.cpp DEPENDE base USA SDL3::SDL3-static)
adam_modulo(gpu device.cpp barriers.cpp frame.cpp commands.cpp pipeline.cpp swapchain.cpp solids.cpp gpu.cpp
  DEPENDE base plataforma USA adam_vulkan)
adam_modulo(render curve.cpp frame_data.cpp matrix.cpp scene.cpp models.cpp levels.cpp preparer.cpp assets.cpp looks.cpp cull.cpp veils.cpp lights.cpp lamp_shadows.cpp bounce.cpp clusters.cpp decals.cpp mist.cpp pools.cpp rays.cpp stages.cpp stir.cpp quality.cpp pipelines.cpp customs.cpp renderer.cpp timeline.cpp shrink.cpp pack.cpp noise.cpp skylight.cpp
  passes/shadows.cpp passes/occlusion.cpp passes/bounce.cpp passes/rays.cpp passes/mirrors.cpp passes/mist.cpp passes/pools.cpp passes/surfaces.cpp passes/tones.cpp passes/temporal.cpp passes/bloom.cpp
  passes/veils.cpp passes/clouds.cpp passes/shutter.cpp passes/focus.cpp passes/sky.cpp passes/water.cpp passes/overlay.cpp passes/screens.cpp water.cpp DEPENDE base estado gpu USA meshoptimizer adam_bc7enc)
adam_shaders(adam_render ${CMAKE_CURRENT_SOURCE_DIR}/render/shaders
  mirrors pools surfaces water)
adam_modulo(interface translator.cpp services.cpp model.cpp effects.cpp painter.cpp own.cpp interface.cpp
  DEPENDE base estado render USA RmlUi::Core)
# A letra de reserva, que vem com o RmlUi: LatoLatin, licença OFL.
target_compile_options(adam_interface PRIVATE --embed-dir=${rmlui_SOURCE_DIR}/Samples/assets -Wno-c23-extensions)
adam_modulo(app options.cpp pacer.cpp files.cpp folder.cpp shaders.cpp shader_words.cpp stash.cpp loader.cpp mentions.cpp keeper.cpp session.cpp pen.cpp opening.cpp picture.cpp navigator.cpp inspector.cpp headless.cpp agent.cpp check.cpp create.cpp icon.cpp pack.cpp play.cpp trace.cpp types.cpp
  DEPENDE base estado jogo plataforma som gpu render interface)

include(${PROJECT_SOURCE_DIR}/cmake/licencas.cmake)
target_compile_options(adam_app PRIVATE --embed-dir=${PROJECT_BINARY_DIR}/licencas --embed-dir=${CMAKE_CURRENT_SOURCE_DIR}/app -Wno-c23-extensions)

adam_programa(adam app/main.cpp app)
# Onde a engine acha o compilador e os próprios shaders, para compilar os de um jogo.
file(WRITE ${PROJECT_BINARY_DIR}/shaders.txt "${slangc}\n${CMAKE_CURRENT_SOURCE_DIR}\n")
