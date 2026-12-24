add_executable(ae_collision_tests
    Core/CollisionTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Utils/SweptAabb.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Managers/CollisionManager.cpp
)

target_include_directories(ae_collision_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_collision_tests PRIVATE cxx_std_20)
target_link_libraries(ae_collision_tests PRIVATE SFML::Graphics)

if(MSVC)
    target_compile_options(ae_collision_tests PRIVATE /W4)
else()
    target_compile_options(ae_collision_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME core.collision COMMAND ae_collision_tests)
set_tests_properties(core.collision PROPERTIES
    LABELS "core;headless"
)

add_test(NAME core.collision.detects_failure COMMAND ae_collision_tests)
set_tests_properties(core.collision.detects_failure PROPERTIES
    ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
    WILL_FAIL TRUE
    LABELS "core;headless;negative"
)

##################################################################################################

add_executable(ae_sprite_animator_tests
    Core/SpriteAnimatorTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Graphics/SpriteAnimator/SpriteAnimator.cpp
)

target_include_directories(ae_sprite_animator_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_sprite_animator_tests PRIVATE cxx_std_20)
target_link_libraries(ae_sprite_animator_tests PRIVATE SFML::Graphics)

if(MSVC)
    target_compile_options(ae_sprite_animator_tests PRIVATE /W4)
else()
    target_compile_options(ae_sprite_animator_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME core.sprite_animator COMMAND ae_sprite_animator_tests)
set_tests_properties(core.sprite_animator PROPERTIES
    LABELS "core;headless;animation"
)

##################################################################################################

add_executable(ae_save_manager_tests
    Core/SaveManagerTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Managers/SaveManager.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Utils/FileLock.cpp
)

target_include_directories(ae_save_manager_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_save_manager_tests PRIVATE cxx_std_20)
target_link_libraries(ae_save_manager_tests PRIVATE
    nlohmann_json::nlohmann_json
    spdlog::spdlog
)

if(MSVC)
    target_compile_options(ae_save_manager_tests PRIVATE /W4)
else()
    target_compile_options(ae_save_manager_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME core.save_manager COMMAND ae_save_manager_tests)
set_tests_properties(core.save_manager PROPERTIES
    LABELS "core;headless;persistence"
)

##################################################################################################

# Un doble sustituye al registro generado.
add_executable(ae_engine_config_tests
    Core/EngineConfigTests.cpp
    Core/ProjectRegistryStub.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Core/EngineConfig.cpp
)

target_include_directories(ae_engine_config_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_engine_config_tests PRIVATE cxx_std_20)
target_link_libraries(ae_engine_config_tests PRIVATE
    SFML::Graphics
    nlohmann_json::nlohmann_json
)

if(MSVC)
    target_compile_options(ae_engine_config_tests PRIVATE /W4)
else()
    target_compile_options(ae_engine_config_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME core.engine_config.valid COMMAND ae_engine_config_tests)
set_tests_properties(core.engine_config.valid PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Config/valid"
    ENVIRONMENT "AE_CONFIG_CASE=valid"
    LABELS "core;headless;config"
)

add_test(NAME core.engine_config.minimal COMMAND ae_engine_config_tests)
set_tests_properties(core.engine_config.minimal PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Config/minimal"
    ENVIRONMENT "AE_CONFIG_CASE=minimal"
    LABELS "core;headless;config"
)

add_test(NAME core.engine_config.invalid COMMAND ae_engine_config_tests)
set_tests_properties(core.engine_config.invalid PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Config/invalid"
    ENVIRONMENT "AE_CONFIG_CASE=invalid"
    LABELS "core;headless;config"
)

add_test(NAME core.engine_config.types COMMAND ae_engine_config_tests)
set_tests_properties(core.engine_config.types PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Config/types"
    ENVIRONMENT "AE_CONFIG_CASE=types"
    LABELS "core;headless;config"
)

# Sin Content/ simula que falta Config.json.
add_test(NAME core.engine_config.missing COMMAND ae_engine_config_tests)
set_tests_properties(core.engine_config.missing PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Config"
    ENVIRONMENT "AE_CONFIG_CASE=missing"
    LABELS "core;headless;config"
)

##################################################################################################

# Carpeta del ejecutable y cuándo entrar en ella.
add_executable(ae_launch_folder_tests
    Core/LaunchFolderTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Utils/LaunchFolder.cpp
)

target_include_directories(ae_launch_folder_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_launch_folder_tests PRIVATE cxx_std_20)

if(MSVC)
    target_compile_options(ae_launch_folder_tests PRIVATE /W4)
else()
    target_compile_options(ae_launch_folder_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME core.launch_folder COMMAND ae_launch_folder_tests)
set_tests_properties(core.launch_folder PROPERTIES
    LABELS "core;headless"
)

##################################################################################################

# Arranque del runner con y sin Content/ al lado.
foreach(case own bare)
    add_executable(ae_runner_start_${case}_tests
        Core/RunnerStartTests.cpp
        Core/ProjectRegistryStub.cpp
        ${PROJECT_SOURCE_DIR}/Engine/Source/Core/RunnerStart.cpp
        ${PROJECT_SOURCE_DIR}/Engine/Source/Utils/LaunchFolder.cpp
        ${PROJECT_SOURCE_DIR}/Engine/Source/Core/EngineConfig.cpp
    )

    target_include_directories(ae_runner_start_${case}_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PROJECT_SOURCE_DIR}/Engine/Include
    )

    target_compile_features(ae_runner_start_${case}_tests PRIVATE cxx_std_20)
    target_link_libraries(ae_runner_start_${case}_tests PRIVATE
        SFML::Graphics
        nlohmann_json::nlohmann_json
    )
    # Cada caso en su propia carpeta de salida.
    set_target_properties(ae_runner_start_${case}_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/RunnerStart/${case}"
    )

    if(MSVC)
        target_compile_options(ae_runner_start_${case}_tests PRIVATE /W4)
    else()
        target_compile_options(ae_runner_start_${case}_tests PRIVATE -Wall -Wextra)
    endif()

    # Se lanzan desde otra carpeta para ver cuál leen.
    add_test(NAME core.runner_start.${case} COMMAND ae_runner_start_${case}_tests)
    set_tests_properties(core.runner_start.${case} PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Config/valid"
        ENVIRONMENT "AE_RUNNER_START_CASE=${case}"
        LABELS "core;headless;config"
    )
endforeach()

# El primero usa el Content/ de Config/minimal.
add_custom_command(TARGET ae_runner_start_own_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Config/minimal/Content"
        "$<TARGET_FILE_DIR:ae_runner_start_own_tests>/Content"
)

##################################################################################################

add_executable(ae_resource_manager_tests
    Core/ResourceManagerTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Managers/ResourceManager.cpp
)

target_include_directories(ae_resource_manager_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_resource_manager_tests PRIVATE cxx_std_20)
target_compile_definitions(ae_resource_manager_tests PRIVATE
    AE_TEST_FONT_PATH="${PROJECT_SOURCE_DIR}/Content/Fonts/Relidux.otf"
)
target_link_libraries(ae_resource_manager_tests PRIVATE
    SFML::Graphics
    SFML::Audio
    spdlog::spdlog
)

if(MSVC)
    target_compile_options(ae_resource_manager_tests PRIVATE /W4)
else()
    target_compile_options(ae_resource_manager_tests PRIVATE -Wall -Wextra)
endif()

# Usa OpenGL, así que es de integración.
add_test(NAME core.resource_manager COMMAND ae_resource_manager_tests)
set_tests_properties(core.resource_manager PROPERTIES
    LABELS "core;integration;graphics;resources"
)

##################################################################################################

add_executable(ae_input_manager_tests
    Core/InputManagerTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Managers/InputManager.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Utils/InputBindings.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Core/InputSettings.cpp
)

target_include_directories(ae_input_manager_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_input_manager_tests PRIVATE cxx_std_20)
target_link_libraries(ae_input_manager_tests PRIVATE SFML::Window nlohmann_json::nlohmann_json)

if(MSVC)
    target_compile_options(ae_input_manager_tests PRIVATE /W4)
else()
    target_compile_options(ae_input_manager_tests PRIVATE -Wall -Wextra)
endif()

# Un doble simula el hardware de entrada.
add_test(NAME core.input_manager COMMAND ae_input_manager_tests)
set_tests_properties(core.input_manager PROPERTIES
    LABELS "core;headless;input"
)

##################################################################################################

add_executable(ae_scene_manager_tests
    Core/SceneManagerTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Managers/SceneManager.cpp
)

target_include_directories(ae_scene_manager_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_scene_manager_tests PRIVATE cxx_std_20)
target_link_libraries(ae_scene_manager_tests PRIVATE spdlog::spdlog)

if(MSVC)
    target_compile_options(ae_scene_manager_tests PRIVATE /W4)
else()
    target_compile_options(ae_scene_manager_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME core.scene_manager COMMAND ae_scene_manager_tests)
set_tests_properties(core.scene_manager PROPERTIES
    LABELS "core;headless;config"
)

##################################################################################################

add_executable(ae_display_settings_tests
    Core/DisplaySettingsTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Core/DisplaySettings.cpp
)

target_include_directories(ae_display_settings_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_display_settings_tests PRIVATE cxx_std_20)
target_link_libraries(ae_display_settings_tests PRIVATE
    SFML::System
    nlohmann_json::nlohmann_json
)

if(MSVC)
    target_compile_options(ae_display_settings_tests PRIVATE /W4)
else()
    target_compile_options(ae_display_settings_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME core.display_settings COMMAND ae_display_settings_tests)
set_tests_properties(core.display_settings PROPERTIES
    LABELS "core;headless;display"
)

##################################################################################################

add_executable(ae_window_manager_tests
    Core/WindowManagerTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Managers/WindowManager.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Core/DisplaySettings.cpp
)

target_include_directories(ae_window_manager_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_window_manager_tests PRIVATE cxx_std_20)
target_link_libraries(ae_window_manager_tests PRIVATE
    SFML::System
    nlohmann_json::nlohmann_json
)

if(MSVC)
    target_compile_options(ae_window_manager_tests PRIVATE /W4)
else()
    target_compile_options(ae_window_manager_tests PRIVATE -Wall -Wextra)
endif()

# Peticiones de ventana con el motor simulado.
add_test(NAME core.window_manager COMMAND ae_window_manager_tests)
set_tests_properties(core.window_manager PROPERTIES
    LABELS "core;headless;display"
)

add_test(NAME core.window_manager.detects_failure COMMAND ae_window_manager_tests)
set_tests_properties(core.window_manager.detects_failure PROPERTIES
    ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
    WILL_FAIL TRUE
    LABELS "core;headless;display;negative"
)

##################################################################################################

add_executable(ae_view_fit_tests
    Graphics/ViewFitTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Graphics/ViewFit.cpp
)

target_include_directories(ae_view_fit_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_view_fit_tests PRIVATE cxx_std_20)
target_link_libraries(ae_view_fit_tests PRIVATE SFML::Graphics)

if(MSVC)
    target_compile_options(ae_view_fit_tests PRIVATE /W4)
else()
    target_compile_options(ae_view_fit_tests PRIVATE -Wall -Wextra)
endif()

# Una vista de SFML no necesita ventana ni OpenGL.
add_test(NAME graphics.view_fit COMMAND ae_view_fit_tests)
set_tests_properties(graphics.view_fit PROPERTIES
    LABELS "graphics;headless;display"
)

##################################################################################################

add_executable(ae_presentation_surface_tests
    Graphics/PresentationSurfaceTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Graphics/PresentationSurface.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Graphics/ViewFit.cpp
)

target_include_directories(ae_presentation_surface_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_presentation_surface_tests PRIVATE cxx_std_20)
target_link_libraries(ae_presentation_surface_tests PRIVATE SFML::Graphics)

if(MSVC)
    target_compile_options(ae_presentation_surface_tests PRIVATE /W4)
else()
    target_compile_options(ae_presentation_surface_tests PRIVATE -Wall -Wextra)
endif()

# Conversión de coordenadas con un destino falso.
add_test(NAME graphics.presentation_surface COMMAND ae_presentation_surface_tests)
set_tests_properties(graphics.presentation_surface PROPERTIES
    LABELS "graphics;headless;display;host"
)

##################################################################################################

add_executable(ae_engine_host_tests
    Core/EngineHostTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Core/EngineHost.cpp
)

target_include_directories(ae_engine_host_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_engine_host_tests PRIVATE cxx_std_20)
target_link_libraries(ae_engine_host_tests PRIVATE SFML::Graphics)

if(MSVC)
    target_compile_options(ae_engine_host_tests PRIVATE /W4)
else()
    target_compile_options(ae_engine_host_tests PRIVATE -Wall -Wextra)
endif()

# Contrato del anfitrión como lógica pura.
add_test(NAME core.engine_host COMMAND ae_engine_host_tests)
set_tests_properties(core.engine_host PROPERTIES
    LABELS "core;headless;host"
)

##################################################################################################

add_executable(ae_engine_shortcuts_tests
    Core/EngineShortcutsTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Core/EngineShortcuts.cpp
)

target_include_directories(ae_engine_shortcuts_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_engine_shortcuts_tests PRIVATE cxx_std_20)
target_link_libraries(ae_engine_shortcuts_tests PRIVATE SFML::Window)

if(MSVC)
    target_compile_options(ae_engine_shortcuts_tests PRIVATE /W4)
else()
    target_compile_options(ae_engine_shortcuts_tests PRIVATE -Wall -Wextra)
endif()

# Atajos del motor frente a la escena.
add_test(NAME core.engine_shortcuts COMMAND ae_engine_shortcuts_tests)
set_tests_properties(core.engine_shortcuts PROPERTIES
    LABELS "core;headless;input"
)

##################################################################################################

add_executable(ae_hex_grid_tests
    Navigation/HexGridTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Navigation/HexGrid.cpp
)

target_include_directories(ae_hex_grid_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_hex_grid_tests PRIVATE cxx_std_20)
target_link_libraries(ae_hex_grid_tests PRIVATE SFML::System)

if(MSVC)
    target_compile_options(ae_hex_grid_tests PRIVATE /W4)
else()
    target_compile_options(ae_hex_grid_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME navigation.hex_grid COMMAND ae_hex_grid_tests)
set_tests_properties(navigation.hex_grid PROPERTIES
    LABELS "navigation;headless"
)

##################################################################################################

add_executable(ae_weighted_search_tests
    Navigation/WeightedSearchTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Navigation/HexGrid.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Navigation/WeightedSearch.cpp
)

target_include_directories(ae_weighted_search_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_weighted_search_tests PRIVATE cxx_std_20)
target_link_libraries(ae_weighted_search_tests PRIVATE SFML::System)

if(MSVC)
    target_compile_options(ae_weighted_search_tests PRIVATE /W4)
else()
    target_compile_options(ae_weighted_search_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME navigation.weighted_search COMMAND ae_weighted_search_tests)
set_tests_properties(navigation.weighted_search PROPERTIES
    LABELS "navigation;headless"
)

##################################################################################################

add_executable(ae_axonometric_tests
    Graphics/Axonometric2DTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Graphics/Projection/Axonometric2D.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Navigation/HexGrid.cpp
)

target_include_directories(ae_axonometric_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_axonometric_tests PRIVATE cxx_std_20)
target_link_libraries(ae_axonometric_tests PRIVATE SFML::System)

if(MSVC)
    target_compile_options(ae_axonometric_tests PRIVATE /W4)
else()
    target_compile_options(ae_axonometric_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME graphics.axonometric2d COMMAND ae_axonometric_tests)
set_tests_properties(graphics.axonometric2d PROPERTIES
    LABELS "graphics;headless;navigation"
)

##################################################################################################

# Núcleo lógico del Character System sin SFML.
add_executable(ae_characters_appearance_tests
    Characters/AppearanceTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Graphics/Characters/CharacterAppearance.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Managers/SaveManager.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Utils/FileLock.cpp
)

target_include_directories(ae_characters_appearance_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_characters_appearance_tests PRIVATE cxx_std_20)
target_link_libraries(ae_characters_appearance_tests PRIVATE
    nlohmann_json::nlohmann_json
    spdlog::spdlog
)

if(MSVC)
    target_compile_options(ae_characters_appearance_tests PRIVATE /W4)
else()
    target_compile_options(ae_characters_appearance_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME characters.appearance COMMAND ae_characters_appearance_tests)
set_tests_properties(characters.appearance PROPERTIES
    LABELS "characters;headless;persistence"
)

##################################################################################################

# Otra representación que solo enlaza JSON.
add_executable(ae_characters_representation_tests
    Characters/RepresentationTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Graphics/Characters/CharacterAppearance.cpp
)

target_include_directories(ae_characters_representation_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_characters_representation_tests PRIVATE cxx_std_20)
target_compile_definitions(ae_characters_representation_tests PRIVATE
    AE_TEST_CHARACTER_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Characters"
)
target_link_libraries(ae_characters_representation_tests PRIVATE
    nlohmann_json::nlohmann_json
)

if(MSVC)
    target_compile_options(ae_characters_representation_tests PRIVATE /W4)
else()
    target_compile_options(ae_characters_representation_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME characters.representation COMMAND ae_characters_representation_tests)
set_tests_properties(characters.representation PROPERTIES
    LABELS "characters;headless"
)

add_test(NAME characters.representation.detects_failure COMMAND ae_characters_representation_tests)
set_tests_properties(characters.representation.detects_failure PROPERTIES
    ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
    WILL_FAIL TRUE
    LABELS "characters;headless;negative"
)

##################################################################################################

# Catálogo 2D sin SFML sobre los catálogos de prueba.
add_executable(ae_characters_catalog_tests
    Characters/CatalogTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Graphics/Characters/CharacterAppearance.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Graphics/Characters/CharacterCatalog2D.cpp
)

target_include_directories(ae_characters_catalog_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_characters_catalog_tests PRIVATE cxx_std_20)
target_compile_definitions(ae_characters_catalog_tests PRIVATE
    AE_TEST_CHARACTER_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Characters"
)
target_link_libraries(ae_characters_catalog_tests PRIVATE
    nlohmann_json::nlohmann_json
    ae_sha256
)

if(MSVC)
    target_compile_options(ae_characters_catalog_tests PRIVATE /W4)
else()
    target_compile_options(ae_characters_catalog_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME characters.catalog COMMAND ae_characters_catalog_tests)
set_tests_properties(characters.catalog PROPERTIES
    LABELS "characters;headless"
)

##################################################################################################

# Suites de sprite, render, pistas, rigs y movimiento.
foreach(suite IN ITEMS sprite render tracks rigs motion)
    if(suite STREQUAL "sprite")
        set(source Characters/SpriteTests.cpp)
        set(labels "characters;headless;animation")
    elseif(suite STREQUAL "tracks")
        set(source Characters/TrackTests.cpp)
        set(labels "characters;headless;animation")
    elseif(suite STREQUAL "rigs")
        set(source Characters/RigTests.cpp)
        set(labels "characters;headless")
    elseif(suite STREQUAL "motion")
        set(source Characters/MotionTests.cpp)
        set(labels "characters;headless;animation")
    else()
        set(source Characters/RenderTests.cpp)
        set(labels "characters;graphics")
    endif()
    add_executable(ae_characters_${suite}_tests
        ${source}
        ${PROJECT_SOURCE_DIR}/Engine/Source/Graphics/Characters/CharacterAppearance.cpp
        ${PROJECT_SOURCE_DIR}/Engine/Source/Graphics/Characters/CharacterCatalog2D.cpp
        ${PROJECT_SOURCE_DIR}/Engine/Source/Graphics/Characters/CharacterSprite2D.cpp
        ${PROJECT_SOURCE_DIR}/Engine/Source/Graphics/SpriteAnimator/SpriteAnimator.cpp
        ${PROJECT_SOURCE_DIR}/Engine/Source/Managers/AnimationManager.cpp
        ${PROJECT_SOURCE_DIR}/Engine/Source/Managers/ResourceManager.cpp
    )
    target_include_directories(ae_characters_${suite}_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PROJECT_SOURCE_DIR}/Engine/Include
    )
    target_compile_features(ae_characters_${suite}_tests PRIVATE cxx_std_20)
    target_compile_definitions(ae_characters_${suite}_tests PRIVATE
        AE_TEST_CHARACTER_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Characters"
    )
    # ResourceManager arrastra el audio.
    target_link_libraries(ae_characters_${suite}_tests PRIVATE
        SFML::Graphics
        SFML::Audio
        nlohmann_json::nlohmann_json
        spdlog::spdlog
        ae_sha256
    )
    if(MSVC)
        target_compile_options(ae_characters_${suite}_tests PRIVATE /W4)
    else()
        target_compile_options(ae_characters_${suite}_tests PRIVATE -Wall -Wextra)
    endif()
    add_test(NAME characters.${suite} COMMAND ae_characters_${suite}_tests)
    set_tests_properties(characters.${suite} PROPERTIES
        LABELS "${labels}"
    )
endforeach()

##################################################################################################

# Consumidor de character-2d enlazado como un juego.
add_executable(ae_characters_consumer_tests
    Characters/ConsumerTests.cpp
    Core/ProjectRegistryStub.cpp
)

target_include_directories(ae_characters_consumer_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(ae_characters_consumer_tests PRIVATE cxx_std_20)
target_compile_definitions(ae_characters_consumer_tests PRIVATE
    AE_TEST_CHARACTER_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Characters"
)
target_link_libraries(ae_characters_consumer_tests PRIVATE awesome_engine)

if(MSVC)
    target_compile_options(ae_characters_consumer_tests PRIVATE /W4)
else()
    target_compile_options(ae_characters_consumer_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME characters.consumer COMMAND ae_characters_consumer_tests)
set_tests_properties(characters.consumer PROPERTIES
    LABELS "characters;graphics;generator"
)

##################################################################################################

# Documento de escena, solo con nlohmann JSON.
add_executable(ae_scene_document_tests
    Core/SceneDocumentTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Scene/Document/SceneDocument.cpp
)

target_include_directories(ae_scene_document_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_scene_document_tests PRIVATE cxx_std_20)
target_compile_definitions(ae_scene_document_tests PRIVATE
    AE_TEST_SCENE_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Scenes"
)
target_link_libraries(ae_scene_document_tests PRIVATE nlohmann_json::nlohmann_json)

if(MSVC)
    target_compile_options(ae_scene_document_tests PRIVATE /W4)
else()
    target_compile_options(ae_scene_document_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME core.scene_document COMMAND ae_scene_document_tests)
set_tests_properties(core.scene_document PROPERTIES
    LABELS "core;headless;persistence"
)

add_test(NAME core.scene_document.detects_failure COMMAND ae_scene_document_tests)
set_tests_properties(core.scene_document.detects_failure PROPERTIES
    ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
    WILL_FAIL TRUE
    LABELS "core;headless;negative"
)

##################################################################################################

# Nivel en ejecución sin ventana.
add_executable(ae_document_world_tests
    Core/DocumentWorldTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Scene/Document/DocumentWorld.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Scene/Document/SceneDocument.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Managers/AnimationManager.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Graphics/SpriteAnimator/SpriteAnimator.cpp
)

target_include_directories(ae_document_world_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_document_world_tests PRIVATE cxx_std_20)
target_link_libraries(ae_document_world_tests PRIVATE SFML::Graphics nlohmann_json::nlohmann_json)

if(MSVC)
    target_compile_options(ae_document_world_tests PRIVATE /W4)
else()
    target_compile_options(ae_document_world_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME core.document_world COMMAND ae_document_world_tests)
set_tests_properties(core.document_world PROPERTIES
    LABELS "core;headless;animation"
)

add_test(NAME core.document_world.detects_failure COMMAND ae_document_world_tests)
set_tests_properties(core.document_world.detects_failure PROPERTIES
    ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
    WILL_FAIL TRUE
    LABELS "core;headless;negative"
)

##################################################################################################

# Escena documental con ventana, texturas y audio.
add_executable(ae_document_scene_tests
    Core/DocumentSceneTests.cpp
    Core/ProjectRegistryStub.cpp
)

target_include_directories(ae_document_scene_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(ae_document_scene_tests PRIVATE cxx_std_20)
target_compile_definitions(ae_document_scene_tests PRIVATE
    AE_TEST_ENGINE_CONTENT="${PROJECT_SOURCE_DIR}/Content"
    AE_TEST_TEMPLATE_LEVEL="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator/Templates/scene-doc@1/Main.json.in"
)
target_link_libraries(ae_document_scene_tests PRIVATE awesome_engine)

if(MSVC)
    target_compile_options(ae_document_scene_tests PRIVATE /W4)
else()
    target_compile_options(ae_document_scene_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME core.document_scene COMMAND ae_document_scene_tests)
set_tests_properties(core.document_scene PROPERTIES
    LABELS "core;integration;graphics;audio"
    RUN_SERIAL TRUE
    TIMEOUT 300
)

##################################################################################################

# Rejilla del menú sin juegos.
add_executable(ae_menu_layout_tests
    Core/MenuLayoutTests.cpp
    ${PROJECT_SOURCE_DIR}/Engine/Source/Scene/Menu/MenuLayout.cpp
)

target_include_directories(ae_menu_layout_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_menu_layout_tests PRIVATE cxx_std_20)
target_link_libraries(ae_menu_layout_tests PRIVATE SFML::Graphics)

if(MSVC)
    target_compile_options(ae_menu_layout_tests PRIVATE /W4)
else()
    target_compile_options(ae_menu_layout_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME core.menu_layout COMMAND ae_menu_layout_tests)
set_tests_properties(core.menu_layout PROPERTIES
    LABELS "core;headless;menu"
)

##################################################################################################

# Registro de proyectos sin ventana.
add_executable(ae_project_registry_tests
    Core/ProjectRegistryTests.cpp
    Core/ProjectRegistryStub.cpp
)

target_include_directories(ae_project_registry_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(ae_project_registry_tests PRIVATE cxx_std_20)
target_link_libraries(ae_project_registry_tests PRIVATE awesome_engine)

if(MSVC)
    target_compile_options(ae_project_registry_tests PRIVATE /W4)
else()
    target_compile_options(ae_project_registry_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME core.project_registry COMMAND ae_project_registry_tests)
set_tests_properties(core.project_registry PROPERTIES
    LABELS "core;headless;generator"
)

##################################################################################################

# Consultas de solo lectura de los gestores.
add_executable(ae_manager_queries_tests
    Core/ManagerQueriesTests.cpp
    Core/ProjectRegistryStub.cpp
)

target_include_directories(ae_manager_queries_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(ae_manager_queries_tests PRIVATE cxx_std_20)
target_link_libraries(ae_manager_queries_tests PRIVATE awesome_engine)

if(MSVC)
    target_compile_options(ae_manager_queries_tests PRIVATE /W4)
else()
    target_compile_options(ae_manager_queries_tests PRIVATE -Wall -Wextra)
endif()

# Es de integración porque abre el audio.
add_test(NAME core.manager_queries COMMAND ae_manager_queries_tests)
set_tests_properties(core.manager_queries PROPERTIES
    LABELS "core;integration;audio;animation"
)

add_test(NAME core.manager_queries.detects_failure COMMAND ae_manager_queries_tests)
set_tests_properties(core.manager_queries.detects_failure PROPERTIES
    ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
    WILL_FAIL TRUE
    LABELS "core;integration;negative"
)

##################################################################################################

# OnService se llama una vez por Update siempre.
if(WIN32)
    add_executable(ae_scene_service_tests Core/SceneServiceTests.cpp)
    target_include_directories(ae_scene_service_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_features(ae_scene_service_tests PRIVATE cxx_std_20)
    # La fábrica se enlaza a mano.
    target_link_libraries(ae_scene_service_tests PRIVATE awesome_engine_project_factory awesome_engine)

    if(MSVC)
        target_compile_options(ae_scene_service_tests PRIVATE /W4)
    else()
        target_compile_options(ae_scene_service_tests PRIVATE -Wall -Wextra)
    endif()

    # Arranca en la escena de prueba, sin menú.
    set(AE_SERVICE_RUN "${CMAKE_CURRENT_BINARY_DIR}/ServiceRun")
    _ae_copy_content("${PROJECT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Service" "${AE_SERVICE_RUN}")
    add_test(NAME core.scene_service COMMAND ae_scene_service_tests)
    set_tests_properties(core.scene_service PROPERTIES
        WORKING_DIRECTORY "${AE_SERVICE_RUN}"
        LABELS "core;integration;host"
        RUN_SERIAL TRUE
    )
endif()

##################################################################################################

# Interfaz extendida con la pausa centrada.
if(WIN32)
    add_executable(ae_interface_dialogs_tests Core/InterfaceDialogsTests.cpp)
    target_include_directories(ae_interface_dialogs_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_features(ae_interface_dialogs_tests PRIVATE cxx_std_20)
    # La fábrica se enlaza a mano.
    target_link_libraries(ae_interface_dialogs_tests PRIVATE awesome_engine_project_factory awesome_engine)

    if(MSVC)
        target_compile_options(ae_interface_dialogs_tests PRIVATE /W4)
    else()
        target_compile_options(ae_interface_dialogs_tests PRIVATE -Wall -Wextra)
    endif()

    # Content/ base y diseño 1600 × 900 con la escena de prueba.
    set(AE_INTERFACE_RUN "${CMAKE_CURRENT_BINARY_DIR}/InterfaceRun")
    _ae_copy_content("${PROJECT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Interface" "${AE_INTERFACE_RUN}")
    add_test(NAME core.interface_dialogs COMMAND ae_interface_dialogs_tests)
    set_tests_properties(core.interface_dialogs PROPERTIES
        WORKING_DIRECTORY "${AE_INTERFACE_RUN}"
        LABELS "core;integration;display;host"
        RUN_SERIAL TRUE
    )

    add_test(NAME core.interface_dialogs.detects_failure COMMAND ae_interface_dialogs_tests)
    set_tests_properties(core.interface_dialogs.detects_failure PROPERTIES
        WORKING_DIRECTORY "${AE_INTERFACE_RUN}"
        ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
        WILL_FAIL TRUE
        LABELS "core;integration;negative"
        RUN_SERIAL TRUE
    )
endif()

##################################################################################################

# Ciclos de escena repetidos sin que nada crezca.
if(WIN32)
    add_executable(ae_scene_cycles_tests Core/SceneCyclesTests.cpp)
    target_include_directories(ae_scene_cycles_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_features(ae_scene_cycles_tests PRIVATE cxx_std_20)
    # La fábrica se enlaza a mano.
    target_link_libraries(ae_scene_cycles_tests PRIVATE awesome_engine_project_factory awesome_engine psapi)

    if(MSVC)
        target_compile_options(ae_scene_cycles_tests PRIVATE /W4)
    else()
        target_compile_options(ae_scene_cycles_tests PRIVATE -Wall -Wextra)
    endif()

    # Content/ base sin escena inicial, en silencio.
    set(AE_CYCLES_RUN "${CMAKE_CURRENT_BINARY_DIR}/CyclesRun")
    _ae_copy_content("${PROJECT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Cycles" "${AE_CYCLES_RUN}")
    add_test(NAME core.scene_cycles COMMAND ae_scene_cycles_tests)
    set_tests_properties(core.scene_cycles PROPERTIES
        WORKING_DIRECTORY "${AE_CYCLES_RUN}"
        LABELS "core;integration;host;audio"
        RUN_SERIAL TRUE
    )

    # Prueba negativa que debe detectar la fuga.
    add_test(NAME core.scene_cycles.detects_failure COMMAND ae_scene_cycles_tests)
    set_tests_properties(core.scene_cycles.detects_failure PROPERTIES
        WORKING_DIRECTORY "${AE_CYCLES_RUN}"
        ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
        WILL_FAIL TRUE
        LABELS "core;integration;negative"
        RUN_SERIAL TRUE
    )
endif()

##################################################################################################

# Red opcional con AE_ENABLE_LAN, todo en 127.0.0.1.
if(AE_ENABLE_LAN)
    set(AE_NETWORK_SOURCE ${PROJECT_SOURCE_DIR}/Engine/Source/Network)

    # Suite de red con sus fuentes y bibliotecas.
    function(ae_network_test topic file)
        cmake_parse_arguments(PARSE_ARGV 2 AE "" "" "SOURCES;LIBS")
        list(TRANSFORM AE_SOURCES PREPEND ${AE_NETWORK_SOURCE}/)
        add_executable(ae_network_${topic}_tests Network/${file} ${AE_SOURCES})
        target_include_directories(ae_network_${topic}_tests PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
            ${PROJECT_SOURCE_DIR}/Engine/Include
        )
        target_compile_features(ae_network_${topic}_tests PRIVATE cxx_std_20)
        target_link_libraries(ae_network_${topic}_tests PRIVATE ${AE_LIBS})
        if(MSVC)
            target_compile_options(ae_network_${topic}_tests PRIVATE /W4)
        else()
            target_compile_options(ae_network_${topic}_tests PRIVATE -Wall -Wextra)
        endif()
        add_test(NAME network.${topic} COMMAND ae_network_${topic}_tests)
        set_tests_properties(network.${topic} PROPERTIES LABELS "lan;headless")
    endfunction()

    # Códec y código de sala sin SFML.
    ae_network_test(compression CompressionTests.cpp SOURCES Compression.cpp)
    ae_network_test(room_code RoomCodeTests.cpp SOURCES RoomCode.cpp)
    ae_network_test(transport TransportTests.cpp SOURCES LanTransport.cpp Compression.cpp LIBS SFML::Network spdlog::spdlog)
    ae_network_test(discovery DiscoveryTests.cpp SOURCES RoomDiscovery.cpp LIBS SFML::Network spdlog::spdlog)
    # Router falso local dentro de la prueba.
    ae_network_test(port_mapping PortMappingTests.cpp SOURCES PortMapping.cpp LanTransport.cpp Compression.cpp LIBS SFML::Network spdlog::spdlog)
    if(WIN32)
        target_link_libraries(ae_network_port_mapping_tests PRIVATE ws2_32)
    endif()

    # Protocolo y servidor de salas en proceso.
    ae_network_test(room_protocol RoomProtocolTests.cpp LIBS ae_room_protocol)
    foreach(suite IN ITEMS server cli)
        if(suite STREQUAL "server")
            set(name network.room_server)
            set(source RoomServer/ServerTests.cpp)
            set(labels "lan;headless")
        else()
            set(name tools.room_server_cli)
            set(source RoomServer/CliTests.cpp)
            set(labels "tools;lan;headless")
        endif()
        add_executable(ae_room_${suite}_tests ${source})
        target_include_directories(ae_room_${suite}_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
        target_link_libraries(ae_room_${suite}_tests PRIVATE ae_room_server)
        if(MSVC)
            target_compile_options(ae_room_${suite}_tests PRIVATE /W4)
        else()
            target_compile_options(ae_room_${suite}_tests PRIVATE -Wall -Wextra)
        endif()
        add_test(NAME ${name} COMMAND ae_room_${suite}_tests)
        set_tests_properties(${name} PROPERTIES LABELS "${labels}" TIMEOUT 300)
    endforeach()
    add_test(NAME network.room_server.detects_failure COMMAND ae_room_server_tests)
    set_tests_properties(network.room_server.detects_failure PROPERTIES
        ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
        WILL_FAIL TRUE
        LABELS "lan;headless;negative"
    )

    # Transporte por salas con un ae-rooms local.
    ae_network_test(relay_transport RelayTransportTests.cpp SOURCES RelayTransport.cpp RoomDirectory.cpp RoomLink.cpp Compression.cpp LIBS ae_room_server SFML::Network spdlog::spdlog)
    ae_network_test(transport_parity TransportParityTests.cpp SOURCES LanTransport.cpp RelayTransport.cpp RoomLink.cpp Compression.cpp LIBS ae_room_server SFML::Network spdlog::spdlog)
    set_tests_properties(network.relay_transport network.transport_parity PROPERTIES TIMEOUT 300)
    add_test(NAME network.relay_transport.detects_failure COMMAND ae_network_relay_transport_tests)
    set_tests_properties(network.relay_transport.detects_failure PROPERTIES
        ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
        WILL_FAIL TRUE
        LABELS "lan;headless;negative"
    )

    # Forzada a fallar, la suite debe fallar.
    add_test(NAME network.compression.detects_failure COMMAND ae_network_compression_tests)
    set_tests_properties(network.compression.detects_failure PROPERTIES
        ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
        WILL_FAIL TRUE
        LABELS "lan;headless;negative"
    )
endif()

##################################################################################################

# El motor no contiene juegos ni sus assets.
add_test(NAME engine.boundary
    COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/Boundary/CheckEngineBoundary.cmake
)
set_tests_properties(engine.boundary PROPERTIES
    LABELS "engine;headless;boundary"
)

# Algo en Games/ debe hacer fallar la frontera.
add_test(NAME engine.boundary.detects_failure
    COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Boundary -P ${CMAKE_CURRENT_SOURCE_DIR}/Boundary/CheckEngineBoundary.cmake
)
set_tests_properties(engine.boundary.detects_failure PROPERTIES
    WILL_FAIL TRUE
    LABELS "engine;headless;boundary;negative"
)

# Incluir el editor o Dear ImGui en el motor falla.
add_test(NAME engine.boundary.detects_editor_header
    COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/BoundaryEditor -P ${CMAKE_CURRENT_SOURCE_DIR}/Boundary/CheckEngineBoundary.cmake
)
set_tests_properties(engine.boundary.detects_editor_header PROPERTIES
    PASS_REGULAR_EXPRESSION "engine sources include editor headers:.*Leak\\.h.*Leak\\.cpp"
    LABELS "engine;headless;boundary;negative"
)

# Incluir CharacterLab en el motor falla.
add_test(NAME engine.boundary.detects_characterlab
    COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/BoundaryCharacterLab -P ${CMAKE_CURRENT_SOURCE_DIR}/Boundary/CheckEngineBoundary.cmake
)
set_tests_properties(engine.boundary.detects_characterlab PROPERTIES
    PASS_REGULAR_EXPRESSION "engine or ae-project sources include CharacterLab headers:.*Engine/Source/Leak\\.cpp"
    LABELS "engine;headless;boundary;negative"
)

# CharacterLab fuera de su carpeta también falla.
add_test(NAME engine.boundary.detects_characterlab_path
    COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/BoundaryCharacterLabPath -P ${CMAKE_CURRENT_SOURCE_DIR}/Boundary/CheckEngineBoundary.cmake
)
set_tests_properties(engine.boundary.detects_characterlab_path PROPERTIES
    PASS_REGULAR_EXPRESSION "CharacterLab sources outside Tools/CharacterLab:.*Tools/Editor/Source/CharacterLabCanvas\\.cpp"
    LABELS "engine;headless;boundary;negative"
)

# Dependencias prohibidas del Character System fallan.
add_test(NAME engine.boundary.detects_character_dependency
    COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/BoundaryCharacters -P ${CMAKE_CURRENT_SOURCE_DIR}/Boundary/CheckEngineBoundary.cmake
)
set_tests_properties(engine.boundary.detects_character_dependency PROPERTIES
    PASS_REGULAR_EXPRESSION "the Character System includes .*Characters/CharacterSprite2D\\.h.*Characters/CharacterAppearance\\.cpp"
    LABELS "engine;headless;boundary;negative;characters"
)

##################################################################################################

# Generador de proyectos sin el motor.
foreach(suite IN ITEMS generator publish remove cli)
    if(suite STREQUAL "generator")
        set(source ProjectGenerator/GeneratorTests.cpp)
    elseif(suite STREQUAL "publish")
        set(source ProjectGenerator/PublishTests.cpp)
    elseif(suite STREQUAL "remove")
        set(source ProjectGenerator/RemoveTests.cpp)
    else()
        set(source ProjectGenerator/CliTests.cpp)
    endif()
    add_executable(ae_project_${suite}_tests ${source})
    target_include_directories(ae_project_${suite}_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_features(ae_project_${suite}_tests PRIVATE cxx_std_20)
    target_compile_definitions(ae_project_${suite}_tests PRIVATE
        AE_PROJECT_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
    )
    target_link_libraries(ae_project_${suite}_tests PRIVATE ae_project_core)
    if(MSVC)
        target_compile_options(ae_project_${suite}_tests PRIVATE /W4 /utf-8)
    else()
        target_compile_options(ae_project_${suite}_tests PRIVATE -Wall -Wextra)
    endif()
endforeach()

# Lanza ae-project y lo corta con el gancho de pruebas.
target_compile_definitions(ae_project_cli_tests PRIVATE AE_PROJECT_EXE="$<TARGET_FILE:ae-project>")
add_dependencies(ae_project_cli_tests ae-project)

add_test(NAME tools.project_generator COMMAND ae_project_generator_tests)
set_tests_properties(tools.project_generator PROPERTIES
    LABELS "tools;headless;generator"
)

add_test(NAME tools.project_publish COMMAND ae_project_publish_tests)
set_tests_properties(tools.project_publish PROPERTIES
    LABELS "tools;headless;generator;persistence"
)

# Retirar y devolver un juego sin borrar nada.
add_test(NAME tools.project_remove COMMAND ae_project_remove_tests)
set_tests_properties(tools.project_remove PROPERTIES
    LABELS "tools;headless;generator;persistence"
)

add_test(NAME tools.project_cli COMMAND ae_project_cli_tests)
set_tests_properties(tools.project_cli PROPERTIES
    LABELS "tools;integration;generator"
)

##################################################################################################

# Muestra compilada de tactical-hex@1.
add_subdirectory(ProjectGenerator/HexSample)

# Muestra compilada de tactical-stealth@1.
add_subdirectory(ProjectGenerator/StealthSample)

##################################################################################################

# Suites del editor, solo con AE_BUILD_EDITOR.
if(AE_BUILD_EDITOR)
    set(AE_EDITOR_DIR ${PROJECT_SOURCE_DIR}/Tools/Editor)

    # Raíz de prueba con un juego mínimo.
    add_subdirectory(Editor/GameRoot)
    # Raíz de prueba del editor de niveles.
    add_subdirectory(Editor/LevelRoot)

    # Suite del editor, con el registro vacío si hay ventana.
    function(ae_editor_test topic file)
        cmake_parse_arguments(PARSE_ARGV 2 AE "" "" "SOURCES;LIBS;LABELS")
        list(TRANSFORM AE_SOURCES PREPEND ${AE_EDITOR_DIR}/Source/)
        add_executable(ae_editor_${topic}_tests Editor/${file} ${AE_SOURCES})
        target_include_directories(ae_editor_${topic}_tests PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
            ${AE_EDITOR_DIR}/Include
            ${AE_EDITOR_DIR}/Source
        )
        target_compile_features(ae_editor_${topic}_tests PRIVATE cxx_std_20)
        target_link_libraries(ae_editor_${topic}_tests PRIVATE ${AE_LIBS})
        if(MSVC)
            target_compile_options(ae_editor_${topic}_tests PRIVATE /W4 /utf-8)
        else()
            target_compile_options(ae_editor_${topic}_tests PRIVATE -Wall -Wextra)
        endif()
        add_test(NAME editor.${topic} COMMAND ae_editor_${topic}_tests)
        set_tests_properties(editor.${topic} PROPERTIES LABELS "editor;${AE_LABELS}")
    endfunction()

    ##################################################################################################

    # Preferencias del editor con guardado seguro.
    ae_editor_test(preferences PreferencesTests.cpp
        SOURCES Preferences.cpp Document.cpp Storage.cpp EditorHome.cpp Platform.cpp
        LIBS ae_project_core ae_file_lock
        LABELS headless persistence
    )

    ##################################################################################################

    # Distribuciones guardadas y predeterminada sin ventana.
    ae_editor_test(layout LayoutTests.cpp
        SOURCES LayoutStore.cpp Document.cpp Storage.cpp DockLayout.cpp
        LIBS ae_project_core ImGui-SFML::ImGui-SFML
        LABELS headless persistence
    )

    add_test(NAME editor.layout.detects_failure COMMAND ae_editor_layout_tests)
    set_tests_properties(editor.layout.detects_failure PROPERTIES
        ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
        WILL_FAIL TRUE
        LABELS "editor;headless;negative"
    )

    ##################################################################################################

    # Monitores de los paneles sin ventana.
    ae_editor_test(monitor_layout MonitorLayoutTests.cpp
        SOURCES MonitorLayout.cpp
        LABELS headless
    )

    ##################################################################################################

    # Imagen del cursor dibujada en CPU.
    ae_editor_test(cursor CursorTests.cpp
        SOURCES CursorImage.cpp
        LIBS SFML::Graphics
        LABELS headless
    )
    target_compile_definitions(ae_editor_cursor_tests PRIVATE
        AE_TEST_ICON_PATH="${PROJECT_SOURCE_DIR}/Content/Textures/Icon.png"
    )

    ##################################################################################################

    # Ratón y foco hacia Dear ImGui, sin ventana.
    ae_editor_test(input InputTests.cpp
        SOURCES EditorInput.cpp
        LIBS ImGui-SFML::ImGui-SFML
        LABELS headless input
    )

    ##################################################################################################

    # Destino de los eventos con un juego alojado.
    ae_editor_test(game_input GameInputTests.cpp
        SOURCES GameInput.cpp
        LIBS awesome_engine
        LABELS headless input
    )

    ##################################################################################################

    # Paneles de los sistemas sin ventana.
    ae_editor_test(system_views SystemViewsTests.cpp
        SOURCES SystemViews.cpp ProjectSettings.cpp Storage.cpp
        LIBS awesome_engine ae_project_core
        LABELS headless persistence
    )
    target_sources(ae_editor_system_views_tests PRIVATE Core/ProjectRegistryStub.cpp)

    add_test(NAME editor.system_views.detects_failure COMMAND ae_editor_system_views_tests)
    set_tests_properties(editor.system_views.detects_failure PROPERTIES
        ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
        WILL_FAIL TRUE
        LABELS "editor;headless;negative"
    )

    ##################################################################################################

    # Editor de niveles sin ventana.
    set(AE_LEVEL_ENGINE_SOURCES
        ${PROJECT_SOURCE_DIR}/Engine/Source/Scene/Document/DocumentWorld.cpp
        ${PROJECT_SOURCE_DIR}/Engine/Source/Scene/Document/SceneDocument.cpp
        ${PROJECT_SOURCE_DIR}/Engine/Source/Managers/AnimationManager.cpp
        ${PROJECT_SOURCE_DIR}/Engine/Source/Graphics/SpriteAnimator/SpriteAnimator.cpp
    )
    ae_editor_test(level_commands LevelCommandsTests.cpp
        SOURCES Levels/LevelEdit.cpp Levels/LevelFiles.cpp Levels/LevelMath.cpp Levels/LevelView.cpp Storage.cpp
        LIBS SFML::Graphics nlohmann_json::nlohmann_json ae_project_core ae_file_lock
        LABELS headless persistence
    )
    target_sources(ae_editor_level_commands_tests PRIVATE ${AE_LEVEL_ENGINE_SOURCES})
    target_include_directories(ae_editor_level_commands_tests PRIVATE ${PROJECT_SOURCE_DIR}/Engine/Include)

    add_test(NAME editor.level_commands.detects_failure COMMAND ae_editor_level_commands_tests)
    set_tests_properties(editor.level_commands.detects_failure PROPERTIES
        ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
        WILL_FAIL TRUE
        LABELS "editor;headless;negative"
    )

    # Vista de edición sin ventana.
    ae_editor_test(level_picking LevelPickingTests.cpp
        SOURCES Levels/LevelMath.cpp Levels/LevelView.cpp
        LIBS SFML::Graphics nlohmann_json::nlohmann_json
        LABELS headless
    )
    target_sources(ae_editor_level_picking_tests PRIVATE ${AE_LEVEL_ENGINE_SOURCES})
    target_include_directories(ae_editor_level_picking_tests PRIVATE ${PROJECT_SOURCE_DIR}/Engine/Include)

    add_test(NAME editor.level_picking.detects_failure COMMAND ae_editor_level_picking_tests)
    set_tests_properties(editor.level_picking.detects_failure PROPERTIES
        ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
        WILL_FAIL TRUE
        LABELS "editor;headless;negative"
    )

    ##################################################################################################

    # Modelo de la Consola y captura del registro del motor.
    ae_editor_test(console ConsoleTests.cpp
        SOURCES ConsoleLog.cpp
        LIBS spdlog::spdlog
        LABELS headless
    )

    ##################################################################################################

    # Las fuentes cubren todos los textos del editor.
    ae_editor_test(fonts FontsTests.cpp
        LIBS ImGui-SFML::ImGui-SFML
        LABELS headless
    )
    target_compile_definitions(ae_editor_fonts_tests PRIVATE
        AE_TEST_TITLE_FONT_PATH="${PROJECT_SOURCE_DIR}/Content/Fonts/Relidux.otf"
        AE_TEST_CONTENT_FONT_PATH="${AE_EDITOR_DIR}/Assets/Fonts/Roboto-Medium.ttf"
    )

    ##################################################################################################

    # Gestor de proyectos sin ventana.
    ae_editor_test(project_store ProjectStoreTests.cpp
        LIBS awesome_engine_editor
        LABELS headless persistence
    )
    target_compile_definitions(ae_editor_project_store_tests PRIVATE
        AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
        AE_TEST_ENGINE_DIR="${PROJECT_SOURCE_DIR}"
    )

    ##################################################################################################

    # El asistente «Nuevo proyecto» hace lo mismo que ae-project.
    ae_editor_test(create_wizard CreateWizardTests.cpp
        LIBS awesome_engine_editor
        LABELS headless persistence
    )
    target_compile_definitions(ae_editor_create_wizard_tests PRIVATE
        AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
    )

    ##################################################################################################

    # Árbol del Explorador sin ventana.
    ae_editor_test(file_tree FileTreeTests.cpp
        LIBS awesome_engine_editor
        LABELS headless
    )
    target_compile_definitions(ae_editor_file_tree_tests PRIVATE
        AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
        AE_TEST_ENGINE_DIR="${PROJECT_SOURCE_DIR}"
    )

    ##################################################################################################

    # Contenido y Detalles sin ventana.
    ae_editor_test(asset_index AssetIndexTests.cpp
        LIBS awesome_engine_editor
        LABELS headless persistence
    )
    target_compile_definitions(ae_editor_asset_index_tests PRIVATE
        AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
        AE_TEST_ENGINE_DIR="${PROJECT_SOURCE_DIR}"
    )

    ##################################################################################################

    # Guardas para eliminar sin perder nada.
    ae_editor_test(delete_guards DeleteGuardsTests.cpp
        LIBS awesome_engine_editor
        LABELS headless persistence
    )
    target_compile_definitions(ae_editor_delete_guards_tests PRIVATE
        AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
    )

    ##################################################################################################

    # Proceso hijo que simula CMake, CTest y el juego.
    if(WIN32)
        add_executable(ae_test_child Editor/ChildHelper.cpp)
        target_compile_features(ae_test_child PRIVATE cxx_std_20)
        if(NOT MSVC)
            target_compile_options(ae_test_child PRIVATE -Wall -Wextra)
        endif()

        # Ejecutor de compilación con el simulador.
        ae_editor_test(process_runner ProcessRunnerTests.cpp
            LIBS awesome_engine_editor
            LABELS headless
        )
        target_compile_definitions(ae_editor_process_runner_tests PRIVATE AE_TEST_CHILD_EXE="$<TARGET_FILE:ae_test_child>")
        add_dependencies(ae_editor_process_runner_tests ae_test_child)

        # Diálogos del sistema desde un hilo MTA.
        ae_editor_test(dialog_thread DialogThreadTests.cpp
            LIBS awesome_engine_editor
            LABELS headless
        )

        # Muestras opcionales sin ventana.
        ae_editor_test(samples SamplesTests.cpp
            LIBS awesome_engine_editor
            LABELS headless
        )
        target_compile_definitions(ae_editor_samples_tests PRIVATE
            AE_TEST_CHILD_EXE="$<TARGET_FILE:ae_test_child>"
            AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
            AE_TEST_FETCH_SCRIPT="${PROJECT_SOURCE_DIR}/Tools/Editor/Scripts/FetchSample.cmake"
            AE_TEST_SAMPLES_MANIFEST="${PROJECT_SOURCE_DIR}/Tools/Editor/Samples/samples.json"
        )
        add_dependencies(ae_editor_samples_tests ae_test_child)
        set_tests_properties(editor.samples PROPERTIES TIMEOUT 300)

        # Editores de raíz lanzados desde el gestor.
        ae_editor_test(root_editors RootEditorsTests.cpp
            LIBS awesome_engine_editor ae_file_lock
            LABELS headless
        )
        target_compile_definitions(ae_editor_root_editors_tests PRIVATE AE_TEST_CHILD_EXE="$<TARGET_FILE:ae_test_child>")
        add_dependencies(ae_editor_root_editors_tests ae_test_child)
        set_tests_properties(editor.root_editors PROPERTIES TIMEOUT 300)
    endif()

    ##################################################################################################

    # Marco de ventanas con mensajes, sin foco ni ratón.
    if(WIN32)
        ae_editor_test(frame FrameTests.cpp
            LIBS awesome_engine_editor AwesomeEngine_scenes awesome_engine_project_factory psapi
            LABELS integration graphics
        )
        target_compile_definitions(ae_editor_frame_tests PRIVATE
            AE_TEST_EDITOR_RUN_DIR="${AE_EDITOR_RUN_DIR}"
        )
        set_tests_properties(editor.frame PROPERTIES
            TIMEOUT 300
            RUN_SERIAL TRUE
        )

        # La prueba editor.frame con una sola ventana.
        if(AE_EDITOR_MULTIVIEWPORT)
            add_test(NAME editor.frame.single_window COMMAND ae_editor_frame_tests --single-window)
            set_tests_properties(editor.frame.single_window PROPERTIES
                TIMEOUT 300
                RUN_SERIAL TRUE
                LABELS "editor;integration;graphics"
            )
        endif()

        ##################################################################################################

        # Paneles fuera de la ventana principal.
        ae_editor_test(viewports ViewportsTests.cpp
            LIBS awesome_engine_editor AwesomeEngine_scenes awesome_engine_project_factory psapi
            LABELS integration graphics
        )
        target_compile_definitions(ae_editor_viewports_tests PRIVATE
            AE_TEST_EDITOR_RUN_DIR="${AE_EDITOR_RUN_DIR}"
        )
        set_tests_properties(editor.viewports PROPERTIES
            TIMEOUT 300
            RUN_SERIAL TRUE
        )

        ##################################################################################################

        # Paneles que vuelven a su monitor o a la principal.
        ae_editor_test(monitors MonitorsTests.cpp
            LIBS awesome_engine_editor AwesomeEngine_scenes awesome_engine_project_factory psapi
            LABELS integration graphics
        )
        target_compile_definitions(ae_editor_monitors_tests PRIVATE
            AE_TEST_EDITOR_RUN_DIR="${AE_EDITOR_RUN_DIR}"
        )
        set_tests_properties(editor.monitors PROPERTIES
            TIMEOUT 300
            RUN_SERIAL TRUE
        )

        ##################################################################################################

        # Gestor de proyectos con ventana.
        ae_editor_test(projects ProjectsTests.cpp
            LIBS awesome_engine_editor AwesomeEngine_scenes awesome_engine_project_factory psapi
            LABELS integration graphics
        )
        target_compile_definitions(ae_editor_projects_tests PRIVATE
            AE_TEST_EDITOR_RUN_DIR="${AE_EDITOR_RUN_DIR}"
            AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
            AE_TEST_CHILD_EXE="$<TARGET_FILE:ae_test_child>"
        )
        add_dependencies(ae_editor_projects_tests ae_test_child)
        set_tests_properties(editor.projects PROPERTIES
            TIMEOUT 300
            RUN_SERIAL TRUE
        )

        ##################################################################################################

        # Explorador, Contenido y Detalles con ventana.
        ae_editor_test(explorer ExplorerTests.cpp
            LIBS awesome_engine_editor AwesomeEngine_scenes awesome_engine_project_factory psapi
            LABELS integration graphics
        )
        target_compile_definitions(ae_editor_explorer_tests PRIVATE
            AE_TEST_EDITOR_RUN_DIR="${AE_EDITOR_RUN_DIR}"
            AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
            AE_TEST_ENGINE_DIR="${PROJECT_SOURCE_DIR}"
        )
        set_tests_properties(editor.explorer PROPERTIES
            TIMEOUT 300
            RUN_SERIAL TRUE
        )

        ##################################################################################################

        # Detalles conserva lo escrito ante otro escritor.
        ae_editor_test(details DetailsTests.cpp
            LIBS awesome_engine_editor AwesomeEngine_scenes awesome_engine_project_factory psapi
            LABELS integration graphics
        )
        target_compile_definitions(ae_editor_details_tests PRIVATE
            AE_TEST_EDITOR_RUN_DIR="${AE_EDITOR_RUN_DIR}"
            AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
        )
        set_tests_properties(editor.details PROPERTIES
            TIMEOUT 300
            RUN_SERIAL TRUE
        )

        ##################################################################################################

        # Limpiar, eliminar y restaurar con ventana.
        ae_editor_test(root_actions RootActionsTests.cpp
            LIBS awesome_engine_editor AwesomeEngine_scenes awesome_engine_project_factory psapi
            LABELS integration graphics persistence
        )
        target_compile_definitions(ae_editor_root_actions_tests PRIVATE
            AE_TEST_EDITOR_RUN_DIR="${AE_EDITOR_RUN_DIR}"
            AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
        )
        set_tests_properties(editor.root_actions PROPERTIES
            TIMEOUT 300
            RUN_SERIAL TRUE
        )

        ##################################################################################################

        # Compilar y ejecutar con el simulador de CMake.
        ae_editor_test(build BuildTests.cpp
            LIBS awesome_engine_editor AwesomeEngine_scenes awesome_engine_project_factory psapi
            LABELS integration graphics
        )
        target_compile_definitions(ae_editor_build_tests PRIVATE
            AE_TEST_EDITOR_RUN_DIR="${AE_EDITOR_RUN_DIR}"
            AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
            AE_TEST_CHILD_EXE="$<TARGET_FILE:ae_test_child>"
        )
        add_dependencies(ae_editor_build_tests ae_test_child)
        set_tests_properties(editor.build PROPERTIES
            TIMEOUT 300
            RUN_SERIAL TRUE
        )

        ##################################################################################################

        # Muestras opcionales con ventana.
        ae_editor_test(samples_ui SamplesUiTests.cpp
            LIBS awesome_engine_editor AwesomeEngine_scenes awesome_engine_project_factory psapi
            LABELS integration graphics
        )
        target_compile_definitions(ae_editor_samples_ui_tests PRIVATE
            AE_TEST_EDITOR_RUN_DIR="${AE_EDITOR_RUN_DIR}"
            AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
            AE_TEST_CHILD_EXE="$<TARGET_FILE:ae_test_child>"
        )
        add_dependencies(ae_editor_samples_ui_tests ae_test_child)
        set_tests_properties(editor.samples_ui PROPERTIES
            TIMEOUT 300
            RUN_SERIAL TRUE
        )

        ##################################################################################################

        # Editor de una raíz y su arranque.
        ae_editor_test(root_editor RootEditorTests.cpp
            LIBS awesome_engine_editor AwesomeEngine_scenes awesome_engine_project_factory psapi
            LABELS integration graphics
        )
        target_compile_definitions(ae_editor_root_editor_tests PRIVATE
            AE_TEST_EDITOR_RUN_DIR="${AE_EDITOR_RUN_DIR}"
            AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
            AE_TEST_GAME_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/Editor/GameRoot"
            AE_TEST_GAME_ROOT_EDITOR="$<TARGET_FILE:ae_game_root_editor>"
            AE_TEST_CHILD_EXE="$<TARGET_FILE:ae_test_child>"
            AE_TEST_ENGINE_ICON="${PROJECT_SOURCE_DIR}/Content/Textures/Icon.png"
        )
        add_dependencies(ae_editor_root_editor_tests ae_game_root_editor ae_test_child)
        set_tests_properties(editor.root_editor PROPERTIES
            TIMEOUT 300
            RUN_SERIAL TRUE
        )

        ##################################################################################################

        # Con GCC, la raíz de prueba firma su enlazador.
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            ae_editor_test(fast_linker FastLinkerTests.cpp LABELS headless)
            target_compile_definitions(ae_editor_fast_linker_tests PRIVATE
                AE_TEST_ROOT_GAME="$<TARGET_FILE:ae_game_root>"
                AE_TEST_ROOT_EDITOR="$<TARGET_FILE:ae_game_root_editor>"
                AE_TEST_LINKER="$<TARGET_PROPERTY:ae_game_root_editor,AE_LINKER>"
            )
            add_dependencies(ae_editor_fast_linker_tests ae_game_root ae_game_root_editor)
            add_test(NAME editor.fast_linker.detects_failure COMMAND ae_editor_fast_linker_tests)
            set_tests_properties(editor.fast_linker.detects_failure PROPERTIES
                ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
                WILL_FAIL TRUE
                LABELS "editor;headless;negative"
            )
        endif()

        ##################################################################################################

        # Vista de juego con el motor en un panel.
        ae_editor_test(game_view GameViewTests.cpp
            LIBS awesome_engine_editor ae_game_root_scenes ae_game_root_editor_panels awesome_engine_project_factory psapi
            LABELS integration graphics
        )
        target_compile_definitions(ae_editor_game_view_tests PRIVATE
            AE_TEST_EDITOR_RUN_DIR="$<TARGET_FILE_DIR:ae_game_root_editor>"
            AE_TEST_GAME_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/Editor/GameRoot"
        )
        add_dependencies(ae_editor_game_view_tests ae_game_root_editor)
        set_tests_properties(editor.game_view PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:ae_game_root_editor>"
            TIMEOUT 300
            RUN_SERIAL TRUE
        )

        ##################################################################################################

        # Paneles de los sistemas con el juego Probe.
        ae_editor_test(system_panels SystemPanelsTests.cpp
            LIBS awesome_engine_editor ae_game_root_scenes ae_game_root_editor_panels awesome_engine_project_factory psapi
            LABELS integration graphics
        )
        target_compile_definitions(ae_editor_system_panels_tests PRIVATE
            AE_TEST_EDITOR_RUN_DIR="$<TARGET_FILE_DIR:ae_game_root_editor>"
            AE_TEST_GAME_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/Editor/GameRoot"
        )
        add_dependencies(ae_editor_system_panels_tests ae_game_root_editor)
        set_tests_properties(editor.system_panels PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:ae_game_root_editor>"
            TIMEOUT 300
            RUN_SERIAL TRUE
        )

        ##################################################################################################

        # Recorrido completo del editor de niveles.
        ae_editor_test(level_editor LevelEditorTests.cpp
            LIBS awesome_engine_editor ae_level_root_scenes awesome_engine_project_factory psapi
            LABELS integration graphics persistence
        )
        target_compile_definitions(ae_editor_level_editor_tests PRIVATE
            AE_TEST_EDITOR_RUN_DIR="$<TARGET_FILE_DIR:ae_level_root_editor>"
            AE_TEST_LEVEL_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/Editor/LevelRoot"
        )
        add_dependencies(ae_editor_level_editor_tests ae_level_root_editor)
        set_tests_properties(editor.level_editor PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:ae_level_root_editor>"
            TIMEOUT 300
            RUN_SERIAL TRUE
        )

        # Herramientas de nivel con ventana.
        ae_editor_test(level_tools LevelToolsTests.cpp
            LIBS awesome_engine_editor ae_level_root_scenes awesome_engine_project_factory psapi
            LABELS integration graphics persistence
        )
        target_compile_definitions(ae_editor_level_tools_tests PRIVATE
            AE_TEST_EDITOR_RUN_DIR="$<TARGET_FILE_DIR:ae_level_root_editor>"
            AE_TEST_LEVEL_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/Editor/LevelRoot"
        )
        add_dependencies(ae_editor_level_tools_tests ae_level_root_editor)
        set_tests_properties(editor.level_tools PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:ae_level_root_editor>"
            TIMEOUT 300
            RUN_SERIAL TRUE
        )
    endif()

    ##################################################################################################

    # Suites de CharacterLab, solo con el editor.
    function(ae_characterlab_test topic file)
        cmake_parse_arguments(PARSE_ARGV 2 AE "" "" "LIBS;LABELS")
        add_executable(ae_characterlab_${topic}_tests CharacterLab/${file})
        target_include_directories(ae_characterlab_${topic}_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
        target_compile_features(ae_characterlab_${topic}_tests PRIVATE cxx_std_20)
        target_link_libraries(ae_characterlab_${topic}_tests PRIVATE ${AE_LIBS})
        target_compile_definitions(ae_characterlab_${topic}_tests PRIVATE
            AE_TEST_CHARACTER_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Characters"
        )
        if(MSVC)
            target_compile_options(ae_characterlab_${topic}_tests PRIVATE /W4 /utf-8)
        else()
            target_compile_options(ae_characterlab_${topic}_tests PRIVATE -Wall -Wextra)
        endif()
        add_test(NAME characterlab.${topic} COMMAND ae_characterlab_${topic}_tests)
        set_tests_properties(characterlab.${topic} PROPERTIES LABELS "characterlab;${AE_LABELS}")
    endfunction()

    # Imagen, capas y documento con historial.
    ae_characterlab_test(document DocumentTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless
    )

    # Borradores canónicos con lectura estricta.
    ae_characterlab_test(drafts DraftTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence
    )

    # Sesión de CharacterLab con la raíz.
    ae_characterlab_test(workbench WorkbenchTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )

    # Trazado y selección del editor de dibujo.
    ae_characterlab_test(raster RasterTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless
    )

    # Herramientas de dibujo sobre un documento.
    ae_characterlab_test(painter PainterTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless
    )

    # Paletas e imágenes PNG de ida y vuelta.
    ae_characterlab_test(palettes PaletteTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence
    )

    # Mesa de importación.
    ae_characterlab_test(import ImportTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )

    # Publicar piezas.
    ae_characterlab_test(publish PublishTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_publish_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_publish_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Fábrica de piezas.
    ae_characterlab_test(assembly AssemblyTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_assembly_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_assembly_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Ensamblaje de personajes.
    ae_characterlab_test(appearance AppearanceTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_appearance_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_appearance_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Apariencias guardadas y su migración.
    ae_characterlab_test(saved SavedTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_saved_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_saved_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Ficha de pieza y su edición.
    ae_characterlab_test(parts PartTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_parts_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_parts_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Rig en edición.
    ae_characterlab_test(rigs RigTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_rigs_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_rigs_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Piezas sobre el rig.
    ae_characterlab_test(rigparts RigPartsTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_rigparts_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_rigparts_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Plantillas de rig.
    ae_characterlab_test(rigtemplates RigTemplateTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_rigtemplates_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_rigtemplates_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Plantilla de rig a partir de piezas separadas.
    ae_characterlab_test(pieces PiecesTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_pieces_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_pieces_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")
    # Línea de tiempo y sus sabotajes.
    ae_characterlab_test(timeline TimelineTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_timeline_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_timeline_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Plantillas de clip.
    ae_characterlab_test(cliptemplates ClipTemplateTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_cliptemplates_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_cliptemplates_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Biblioteca de recursos con un paquete compartido.
    ae_characterlab_test(library LibraryTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_library_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_library_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Equipamiento desde CharacterLab.
    ae_characterlab_test(equipment EquipmentTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless characters
    )
    target_include_directories(ae_characterlab_equipment_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_equipment_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Los once pasos con dos juegos en procesos propios.
    add_executable(ae_characters_journey_consumer
        Characters/JourneyConsumer.cpp
        Core/ProjectRegistryStub.cpp
    )
    target_include_directories(ae_characters_journey_consumer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_features(ae_characters_journey_consumer PRIVATE cxx_std_20)
    target_link_libraries(ae_characters_journey_consumer PRIVATE awesome_engine)
    if(MSVC)
        target_compile_options(ae_characters_journey_consumer PRIVATE /W4 /utf-8)
    else()
        target_compile_options(ae_characters_journey_consumer PRIVATE -Wall -Wextra)
    endif()
    ae_characterlab_test(journey JourneyTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS integration persistence characters
    )
    add_dependencies(ae_characterlab_journey_tests ae_characters_journey_consumer)
    target_include_directories(ae_characterlab_journey_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_journey_tests PRIVATE
        AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
        AE_TEST_JOURNEY_CONSUMER="$<TARGET_FILE:ae_characters_journey_consumer>"
    )

    # Perfiles de perspectiva.
    ae_characterlab_test(perspectives PerspectiveTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS integration persistence characters
    )
    add_dependencies(ae_characterlab_perspectives_tests ae_characters_journey_consumer)
    target_include_directories(ae_characterlab_perspectives_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_perspectives_tests PRIVATE
        AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
        AE_TEST_JOURNEY_CONSUMER="$<TARGET_FILE:ae_characters_journey_consumer>"
    )

    # Maniquíes de prueba del motor.
    ae_characterlab_test(mannequins MannequinTests.cpp
        LIBS awesome_engine_mannequins
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_mannequins_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_mannequins_tests PRIVATE
        AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
        AE_TEST_MANNEQUINS_DIR="${PROJECT_SOURCE_DIR}/Tools/CharacterLab/Mannequins"
    )

    # Espacio «Personajes» con clics, solo en Windows.
    if(WIN32)
        ae_characterlab_test(workspace WorkspaceTests.cpp
            LIBS awesome_engine_characterlab awesome_engine_editor AwesomeEngine_scenes awesome_engine_project_factory psapi
            LABELS integration graphics
        )
        target_include_directories(ae_characterlab_workspace_tests PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/Editor
            ${AE_EDITOR_DIR}/Source
        )
        target_compile_definitions(ae_characterlab_workspace_tests PRIVATE
            AE_TEST_EDITOR_RUN_DIR="${AE_EDITOR_RUN_DIR}"
            AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
        )
        set_tests_properties(characterlab.workspace PROPERTIES
            TIMEOUT 300
            RUN_SERIAL TRUE
        )
    endif()
endif()

##################################################################################################

# Sondas de rendimiento, fuera de CTest.
if(AE_PERFORMANCE_PROBES)
    add_subdirectory(Performance)
endif()