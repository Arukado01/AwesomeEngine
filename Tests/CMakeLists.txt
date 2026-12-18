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

# El doble de ProjectRegistryStub.cpp ocupa el lugar del registro que genera ae-project.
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

# Fixtures/Config no tiene Content/: simula que falta Config.json.
add_test(NAME core.engine_config.missing COMMAND ae_engine_config_tests)
set_tests_properties(core.engine_config.missing PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Config"
    ENVIRONMENT "AE_CONFIG_CASE=missing"
    LABELS "core;headless;config"
)

##################################################################################################

# La carpeta del ejecutable: su ruta y entrar en ella, desde otro directorio de trabajo, solo si tiene lo que se le pide.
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

# El arranque del runner, enlazado como en un juego: dos ejecutables iguales, uno con su Content/ al lado y otro sin él.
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
    # Cada uno en su carpeta de salida: lo que hay junto al ejecutable es parte del caso y nadie más escribe ahí.
    set_target_properties(ae_runner_start_${case}_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/RunnerStart/${case}"
    )

    if(MSVC)
        target_compile_options(ae_runner_start_${case}_tests PRIVATE /W4)
    else()
        target_compile_options(ae_runner_start_${case}_tests PRIVATE -Wall -Wextra)
    endif()

    # Los dos se lanzan desde Fixtures/Config/valid, que tiene otro Content/: cuál leyeron dice dónde se situaron.
    add_test(NAME core.runner_start.${case} COMMAND ae_runner_start_${case}_tests)
    set_tests_properties(core.runner_start.${case} PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Config/valid"
        ENVIRONMENT "AE_RUNNER_START_CASE=${case}"
        LABELS "core;headless;config"
    )
endforeach()

# El Content/ del primero es el de Fixtures/Config/minimal, que no declara juegos ni primera escena.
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

# Usa OpenGL (texturas y glifos): es de integración, no headless.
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

# Sin ventana: el hardware lo simula un doble y SFML no actualiza los mandos.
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

# Lo que una escena pide de la ventana y lo que el motor le cuenta: sin ventana, el motor lo simula la prueba.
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

# sf::View es solo matemática: no necesita ventana ni contexto OpenGL.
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

# La conversión de SFML entre píxeles y coordenadas solo usa el tamaño del destino: se prueba con uno falso, sin ventana.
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

# El contrato del anfitrión y sus reglas (pausa, reproducción y eventos) son lógica pura: sin ventana ni motor en marcha.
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

# Qué teclas y botones se queda el motor y cuáles deja a la escena que atiende su pausa o su cierre: lógica pura.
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

# Núcleo lógico del Character System: sin SFML, así que una cabecera gráfica no compilaría aquí.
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

# Catálogo 2D: tampoco usa SFML; lee los catálogos de prueba de Fixtures/Characters (A, B y el paquete Common).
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

# Compositor y reloj: el consumidor técnico sin ventana y la prueba que dibuja en una textura de render.
# Pistas: piernas y torso con acciones distintas unidos por la pelvis, posturas y límites a la medida de noTrace.
# Rigs: el rango de cada articulación por vista, las uniones entre piezas y las plantillas de rig con sus derivadas.
# Movimiento: el largo de cada hueso, los apoyos y el avance de cada acción, la silueta, las plantillas de clip y la
# proyección del arte de una pieza.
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
    # ResourceManager trae el audio aunque estas pruebas solo pidan texturas.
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

# Consumidor técnico de character-2d: enlaza el motor entero como un juego y abre su catálogo por la tabla del registro.
# El doble de ProjectRegistryStub.cpp da el menú que gConfig pide al construirse; la tabla de catálogos la define la prueba.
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

# Documento de escena: sin ventana ni SFML; enlaza solo nlohmann JSON, así que una cabecera gráfica no compilaría aquí.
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

# Nivel en ejecución: instancias, orden de actualización, disparadores y cambios diferidos, sin ventana ni recursos.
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

# Escena documental: con ventana, texturas y audio, como un juego. Su TempWorkspace copia la base de Content/
# del motor que el contexto lee al construirse, nunca Save.json; el doble del registro da el menú que pide gConfig.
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

# Rejilla del menú sin ventana: el caso sin juegos no calcula columnas ni divide entre cero.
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

# Registro de proyectos: un nombre repetido se rechaza y la tabla de catálogos se consulta sin ventana.
# Enlaza la biblioteca del motor; los dobles sustituyen a lo que ae-project genera para cada ejecutable.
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

# Consultas de solo lectura que los paneles del editor leen de los gestores: tiempo, audio, animación y partículas.
# Enlaza la biblioteca del motor; el doble sustituye al registro que genera ae-project, que gConfig usa al construirse.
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

# Crea fuentes de sonido y abre el dispositivo de audio: es de integración, como core.resource_manager.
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

# Gancho de servicio de sesión: un Engine de verdad llama a OnService una vez por Update también sin foco, con la pausa abierta y en pausa o detenido.
# Solo Windows: la ventana es hija de otra que nunca se muestra, así no aparece nada ni se roba el foco.
if(WIN32)
    add_executable(ae_scene_service_tests Core/SceneServiceTests.cpp)
    target_include_directories(ae_scene_service_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_features(ae_scene_service_tests PRIVATE cxx_std_20)
    # Las bibliotecas de objetos no se enlazan de forma transitiva: la fábrica se nombra; el registro lo pone la propia prueba.
    target_link_libraries(ae_scene_service_tests PRIVATE awesome_engine_project_factory awesome_engine)

    if(MSVC)
        target_compile_options(ae_scene_service_tests PRIVATE /W4)
    else()
        target_compile_options(ae_scene_service_tests PRIVATE -Wall -Wextra)
    endif()

    # Corre con el Content/ base del motor y un Config.json cuya escena inicial es la de prueba: el menú (y su música) nunca entra.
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

# Interfaz extendida: con RenderPolicy::extendInterface, TGUI ocupa el diseño extendido de la escena y la pausa y la pregunta de pantalla se centran en él.
# Solo Windows: un Engine de verdad y los dos diálogos solos, en ventanas hijas de otra que nunca se muestra; nada aparece ni roba el foco.
if(WIN32)
    add_executable(ae_interface_dialogs_tests Core/InterfaceDialogsTests.cpp)
    target_include_directories(ae_interface_dialogs_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_features(ae_interface_dialogs_tests PRIVATE cxx_std_20)
    # Las bibliotecas de objetos no se enlazan de forma transitiva: la fábrica se nombra; el registro lo pone la propia prueba.
    target_link_libraries(ae_interface_dialogs_tests PRIVATE awesome_engine_project_factory awesome_engine)

    if(MSVC)
        target_compile_options(ae_interface_dialogs_tests PRIVATE /W4)
    else()
        target_compile_options(ae_interface_dialogs_tests PRIVATE -Wall -Wextra)
    endif()

    # El Content/ base del motor y un Config.json de diseño 1600 × 900 cuya escena inicial es la de prueba.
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

# Transporte opcional: solo existe con AE_ENABLE_LAN=ON y cada suite compila lo que prueba.
# Todo escucha y envía en 127.0.0.1: nada se difunde a la red local ni sale a internet, y el cortafuegos de Windows no pregunta.
if(AE_ENABLE_LAN)
    set(AE_NETWORK_SOURCE ${PROJECT_SOURCE_DIR}/Engine/Source/Network)

    # ae_network_test(<tema> <Archivo>Tests.cpp [SOURCES <cpp de Engine/Source/Network>...] [LIBS <bibliotecas>...])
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

    # El códec y el código de sala son lógica pura: sin SFML.
    ae_network_test(compression CompressionTests.cpp SOURCES Compression.cpp)
    ae_network_test(room_code RoomCodeTests.cpp SOURCES RoomCode.cpp)
    ae_network_test(transport TransportTests.cpp SOURCES LanTransport.cpp Compression.cpp LIBS SFML::Network spdlog::spdlog)
    ae_network_test(discovery DiscoveryTests.cpp SOURCES RoomDiscovery.cpp LIBS SFML::Network spdlog::spdlog)
    # El router de mentira vive en la propia prueba, en 127.0.0.1; la apertura pide además la IP local del transporte.
    ae_network_test(port_mapping PortMappingTests.cpp SOURCES PortMapping.cpp LanTransport.cpp Compression.cpp LIBS SFML::Network spdlog::spdlog)
    if(WIN32)
        target_link_libraries(ae_network_port_mapping_tests PRIVATE ws2_32)
    endif()

    # Punto de encuentro: el protocolo es lógica pura; el servidor, en el proceso, con relojes inyectados y clientes TCP a mano.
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

    # Transporte por el punto de encuentro: un ae-rooms de verdad en el proceso, por 127.0.0.1; la paridad pasa el mismo guion por los dos caminos.
    ae_network_test(relay_transport RelayTransportTests.cpp SOURCES RelayTransport.cpp RoomDirectory.cpp RoomLink.cpp Compression.cpp LIBS ae_room_server SFML::Network spdlog::spdlog)
    ae_network_test(transport_parity TransportParityTests.cpp SOURCES LanTransport.cpp RelayTransport.cpp RoomLink.cpp Compression.cpp LIBS ae_room_server SFML::Network spdlog::spdlog)
    set_tests_properties(network.relay_transport network.transport_parity PROPERTIES TIMEOUT 300)
    add_test(NAME network.relay_transport.detects_failure COMMAND ae_network_relay_transport_tests)
    set_tests_properties(network.relay_transport.detects_failure PROPERTIES
        ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
        WILL_FAIL TRUE
        LABELS "lan;headless;negative"
    )

    # Una suite que no puede fallar no prueba nada: forzada a fallar, debe fallar.
    add_test(NAME network.compression.detects_failure COMMAND ae_network_compression_tests)
    set_tests_properties(network.compression.detects_failure PROPERTIES
        ENVIRONMENT "AE_TEST_FORCE_FAIL=1"
        WILL_FAIL TRUE
        LABELS "lan;headless;negative"
    )
endif()

##################################################################################################

# Frontera: el árbol del motor no vuelve a contener fuentes de juego ni assets de proyectos.
add_test(NAME engine.boundary
    COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/Boundary/CheckEngineBoundary.cmake
)
set_tests_properties(engine.boundary PROPERTIES
    LABELS "engine;headless;boundary"
)

# Un árbol con algo en Games/ debe fallar: la comprobación no puede dar un falso verde.
add_test(NAME engine.boundary.detects_failure
    COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/Boundary -P ${CMAKE_CURRENT_SOURCE_DIR}/Boundary/CheckEngineBoundary.cmake
)
set_tests_properties(engine.boundary.detects_failure PROPERTIES
    WILL_FAIL TRUE
    LABELS "engine;headless;boundary;negative"
)

# Una fuente del motor que incluye el editor o Dear ImGui debe fallar, y por ese motivo: se exige su mensaje.
add_test(NAME engine.boundary.detects_editor_header
    COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/BoundaryEditor -P ${CMAKE_CURRENT_SOURCE_DIR}/Boundary/CheckEngineBoundary.cmake
)
set_tests_properties(engine.boundary.detects_editor_header PROPERTIES
    PASS_REGULAR_EXPRESSION "engine sources include editor headers:.*Leak\\.h.*Leak\\.cpp"
    LABELS "engine;headless;boundary;negative"
)

# Una fuente del motor que incluye CharacterLab debe fallar, y por ese motivo.
add_test(NAME engine.boundary.detects_characterlab
    COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/BoundaryCharacterLab -P ${CMAKE_CURRENT_SOURCE_DIR}/Boundary/CheckEngineBoundary.cmake
)
set_tests_properties(engine.boundary.detects_characterlab PROPERTIES
    PASS_REGULAR_EXPRESSION "engine or ae-project sources include CharacterLab headers:.*Engine/Source/Leak\\.cpp"
    LABELS "engine;headless;boundary;negative"
)

# Un archivo de CharacterLab fuera de Tools/CharacterLab (aquí, entre las fuentes del editor) también.
add_test(NAME engine.boundary.detects_characterlab_path
    COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/BoundaryCharacterLabPath -P ${CMAKE_CURRENT_SOURCE_DIR}/Boundary/CheckEngineBoundary.cmake
)
set_tests_properties(engine.boundary.detects_characterlab_path PROPERTIES
    PASS_REGULAR_EXPRESSION "CharacterLab sources outside Tools/CharacterLab:.*Tools/Editor/Source/CharacterLabCanvas\\.cpp"
    LABELS "engine;headless;boundary;negative"
)

# Un Character System que incluye el generador, o un núcleo lógico que incluye SFML, debe fallar por ese motivo.
add_test(NAME engine.boundary.detects_character_dependency
    COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}/Fixtures/BoundaryCharacters -P ${CMAKE_CURRENT_SOURCE_DIR}/Boundary/CheckEngineBoundary.cmake
)
set_tests_properties(engine.boundary.detects_character_dependency PROPERTIES
    PASS_REGULAR_EXPRESSION "the Character System includes .*Characters/CharacterSprite2D\\.h.*Characters/CharacterAppearance\\.cpp"
    LABELS "engine;headless;boundary;negative;characters"
)

##################################################################################################

# Generador de proyectos: solo enlaza ae_project_core (nlohmann_json), igual que la CLI; nunca el motor.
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

# La prueba de procesos lanza el ae-project recién compilado y lo corta en seco con el gancho de pruebas.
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

# Retirar y devolver un juego: nada se borra, todo va a.ae-trash, y cada corte se completa o se deshace.
add_test(NAME tools.project_remove COMMAND ae_project_remove_tests)
set_tests_properties(tools.project_remove PROPERTIES
    LABELS "tools;headless;generator;persistence"
)

add_test(NAME tools.project_cli COMMAND ae_project_cli_tests)
set_tests_properties(tools.project_cli PROPERTIES
    LABELS "tools;integration;generator"
)

##################################################################################################

# Muestra de tactical-hex@1: la plantilla hex-demo@1 rellenada para un juego de prueba, compilada con el build del
# motor y probada como un proyecto: cada casilla se selecciona con cualquier zoom y la ficha sigue la ruta más barata.
add_subdirectory(ProjectGenerator/HexSample)

# Muestra de tactical-stealth@1: la plantilla stealth-demo@1, compilada y probada igual.
# El escenario se proyecta en dos alturas y anular el obstáculo cambia lo que ve el observador sin mover al actor.
add_subdirectory(ProjectGenerator/StealthSample)

##################################################################################################

# Editor: sus suites solo existen con AE_BUILD_EDITOR. Cada una compila los módulos que prueba, sin ventana.
if(AE_BUILD_EDITOR)
    set(AE_EDITOR_DIR ${PROJECT_SOURCE_DIR}/Tools/Editor)

    # Raíz de prueba con un juego mínimo: da ae_game_root, sus escenas y ae_game_root_editor, el editor de esa raíz.
    add_subdirectory(Editor/GameRoot)
    # Raíz de prueba del editor de niveles: Isla, un juego level-2d; da ae_level_root, sus escenas y ae_level_root_editor.
    add_subdirectory(Editor/LevelRoot)

    # ae_editor_test(<tema> <Archivo>Tests.cpp [SOURCES <cpp del editor>...] [LIBS <bibliotecas>...] [LABELS <etiquetas>...])
    # Las de ventana sin juego propio enlazan, como AwesomeEditor, el registro vacío del motor: el editor lee gConfig.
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

    # Carpeta del editor y preferences.json: sustitución segura, archivo dañado y versión futura, sobre TempWorkspace.
    ae_editor_test(preferences PreferencesTests.cpp
        SOURCES Preferences.cpp Document.cpp Storage.cpp EditorHome.cpp Platform.cpp
        LIBS ae_project_core ae_file_lock
        LABELS headless persistence
    )

    ##################################################################################################

    # Distribuciones: el almacén con nombre y de sesión, y la predeterminada sobre un Dear ImGui sin ventana ni OpenGL.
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

    # Paneles fuera de la principal y sus monitores: qué monitor se anota y adónde vuelve cada panel, sin ventana.
    ae_editor_test(monitor_layout MonitorLayoutTests.cpp
        SOURCES MonitorLayout.cpp
        LABELS headless
    )

    ##################################################################################################

    # Imagen del cursor del motor: geometría y dibujo en CPU, con el icono real del motor leído en solo lectura.
    ae_editor_test(cursor CursorTests.cpp
        SOURCES CursorImage.cpp
        LIBS SFML::Graphics
        LABELS headless
    )
    target_compile_definitions(ae_editor_cursor_tests PRIVATE
        AE_TEST_ICON_PATH="${PROJECT_SOURCE_DIR}/Content/Textures/Icon.png"
    )

    ##################################################################################################

    # Traducción del ratón y del foco a Dear ImGui, sin ventana: los eventos de SFML se construyen a mano.
    ae_editor_test(input InputTests.cpp
        SOURCES EditorInput.cpp
        LIBS ImGui-SFML::ImGui-SFML
        LABELS headless input
    )

    ##################################################################################################

    # Destino de los eventos con un juego alojado: foco de juego, teclado, ratón, mando y repeticiones, sin ventana.
    ae_editor_test(game_input GameInputTests.cpp
        SOURCES GameInput.cpp
        LIBS awesome_engine
        LABELS headless input
    )

    ##################################################################################################

    # Paneles de los sistemas y Ajustes del proyecto, sin ventana.
    # Percentiles de frame, controles en palabras, cargas fallidas, cambios de Save.json y el borrador de Content/Config.json.
    # El doble del registro generado completa gConfig y EngineConfig::Parse, como en core.engine_config.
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

    # Editor de niveles sin ventana: órdenes, deshacer y rehacer, arrastres, portapapeles, historial y archivos de nivel.
    # Compila el documento y el nivel en ejecución del motor, como core.document_world, en lugar de enlazar awesome_engine.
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

    # La vista de edición sin ventana: cámara libre, selección con un píxel de tolerancia, recuadro, asas y manipuladores.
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

    # Las dos fuentes del editor cubren todos los textos de su interfaz. El atlas se construye en CPU.
    ae_editor_test(fonts FontsTests.cpp
        LIBS ImGui-SFML::ImGui-SFML
        LABELS headless
    )
    target_compile_definitions(ae_editor_fonts_tests PRIVATE
        AE_TEST_TITLE_FONT_PATH="${PROJECT_SOURCE_DIR}/Content/Fonts/Relidux.otf"
        AE_TEST_CONTENT_FONT_PATH="${AE_EDITOR_DIR}/Assets/Fonts/Roboto-Medium.ttf"
    )

    ##################################################################################################

    # Gestor de proyectos sin ventana: projects.json, estado de cada raíz y alta de una existente, con el catálogo real.
    ae_editor_test(project_store ProjectStoreTests.cpp
        LIBS awesome_engine_editor
        LABELS headless persistence
    )
    target_compile_definitions(ae_editor_project_store_tests PRIVATE
        AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
        AE_TEST_ENGINE_DIR="${PROJECT_SOURCE_DIR}"
    )

    ##################################################################################################

    # Asistente «Nuevo proyecto»: mismos bytes y mismo plan que ae-project, y los conflictos antes de escribir.
    ae_editor_test(create_wizard CreateWizardTests.cpp
        LIBS awesome_engine_editor
        LABELS headless persistence
    )
    target_compile_definitions(ae_editor_create_wizard_tests PRIVATE
        AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
    )

    ##################################################################################################

    # Explorador sin ventana: el árbol de una raíz por juego, completo frente al disco y sin seguir enlaces.
    ae_editor_test(file_tree FileTreeTests.cpp
        LIBS awesome_engine_editor
        LABELS headless
    )
    target_compile_definitions(ae_editor_file_tree_tests PRIVATE
        AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
        AE_TEST_ENGINE_DIR="${PROJECT_SOURCE_DIR}"
    )

    ##################################################################################################

    # Contenido y Detalles sin ventana: origen de los assets, filtros, vista previa, importar, asignar y menú.
    ae_editor_test(asset_index AssetIndexTests.cpp
        LIBS awesome_engine_editor
        LABELS headless persistence
    )
    target_compile_definitions(ae_editor_asset_index_tests PRIVATE
        AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
        AE_TEST_ENGINE_DIR="${PROJECT_SOURCE_DIR}"
    )

    ##################################################################################################

    # Eliminar sin perder nada: las guardas de «Eliminar del disco», limpiar la compilación conservando lo del
    # jugador, quitar de la lista y la raíz abierta en un editor. Con AE_TEST_RECYCLE_BIN=1, también la papelera de Windows.
    ae_editor_test(delete_guards DeleteGuardsTests.cpp
        LIBS awesome_engine_editor
        LABELS headless persistence
    )
    target_compile_definitions(ae_editor_delete_guards_tests PRIVATE
        AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
    )

    ##################################################################################################

    # Proceso hijo de las pruebas de compilación: imprime, duerme, lanza un nieto y hace de CMake, CTest y del juego.
    # Solo en Windows, como los objetos de trabajo con los que el editor termina el árbol entero.
    if(WIN32)
        add_executable(ae_test_child Editor/ChildHelper.cpp)
        target_compile_features(ae_test_child PRIVATE cxx_std_20)
        if(NOT MSVC)
            target_compile_options(ae_test_child PRIVATE -Wall -Wextra)
        endif()

        # Ejecutor de compilación sin ventana: salida, cancelar el árbol entero, errores por archivo y línea
        # herramientas que faltan y una sola compilación por carpeta. Con el simulador: nada se compila de verdad.
        ae_editor_test(process_runner ProcessRunnerTests.cpp
            LIBS awesome_engine_editor
            LABELS headless
        )
        target_compile_definitions(ae_editor_process_runner_tests PRIVATE AE_TEST_CHILD_EXE="$<TARGET_FILE:ae_test_child>")
        add_dependencies(ae_editor_process_runner_tests ae_test_child)

        # Diálogos del sistema con el hilo del editor en MTA: el trabajo va a un hilo STA y la dueña contesta mientras espera.
        ae_editor_test(dialog_thread DialogThreadTests.cpp
            LIBS awesome_engine_editor
            LABELS headless
        )

        # Muestras opcionales sin ventana: el manifiesto fijado y la descarga verificada con remotos locales (file://).
        # Con AE_TEST_NETWORK=1, además las demos de verdad desde GitHub.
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

        # Editores de raíz desde el gestor: compilar solo <proyecto>_editor, abrirlo en su propio proceso, traerlo al
        # frente y reabrirlo tras «Compilar y reabrir». El simulador hace de CMake y del editor de la raíz.
        ae_editor_test(root_editors RootEditorsTests.cpp
            LIBS awesome_engine_editor ae_file_lock
            LABELS headless
        )
        target_compile_definitions(ae_editor_root_editors_tests PRIVATE AE_TEST_CHILD_EXE="$<TARGET_FILE:ae_test_child>")
        add_dependencies(ae_editor_root_editors_tests ae_test_child)
        set_tests_properties(editor.root_editors PROPERTIES TIMEOUT 300)
    endif()

    ##################################################################################################

    # Marco de ventanas completo. Abre la ventana del editor y la maneja con mensajes publicados en ella:
    # no necesita el foco ni mueve el ratón de quien usa el equipo. Solo en Windows, que es donde existe esa vía.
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

        # editor.frame otra vez, con los paneles limitados a la ventana principal: el editor de una sola ventana.
        if(AE_EDITOR_MULTIVIEWPORT)
            add_test(NAME editor.frame.single_window COMMAND ae_editor_frame_tests --single-window)
            set_tests_properties(editor.frame.single_window PROPERTIES
                TIMEOUT 300
                RUN_SERIAL TRUE
                LABELS "editor;integration;graphics"
            )
        endif()

        ##################################################################################################

        # Paneles fuera de la ventana principal: desacoplar, responder, acoplar dentro, devolver, minimizar
        # y cincuenta ciclos sin crecer. Con AE_EDITOR_MULTIVIEWPORT en OFF comprueba que los paneles no salen.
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

        # Distribuciones con paneles fuera de la principal: vuelven a su monitor, y a la principal si este no está.
        # Con un solo monitor, la sesión guardada simula el que falta o el que cambió de sitio.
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

        # Gestor de proyectos con ventana: arranca solo con el gestor, añade raíces, crea con el asistente y abre
        # el editor de la raíz creada, con el simulador como CMake y como ese editor.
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

        # Explorador, Contenido y Detalles con ventana. Con AE_TEST_DEMOS_ROOT recorre también AwesomeDemos.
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

        # Detalles mientras otro escritor cambia la raíz: lo escrito sin guardar sobrevive y se guardan los dos cambios.
        # El conflicto se provoca con add-part en otro hilo, parado con el bloqueo de autoría tomado.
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

        # Eliminar sin perder nada con ventana: limpiar, eliminar con sus guardas, quitar de la lista, y retirar y
        # restaurar un juego desde Detalles y el Explorador. Con AE_TEST_RECYCLE_BIN=1, también la papelera de Windows.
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

        # Compilar y ejecutar con ventana, con el simulador de CMake. Con AE_TEST_REAL_BUILD=1 y AE_TEST_DEPS_DIR
        # repite el recorrido con las herramientas de verdad sobre una raíz recién creada: son minutos, así que en la QA se
        # lanza el ejecutable directamente y no pasa por el límite de CTest.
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

        # Muestras opcionales con ventana: la tarjeta de bienvenida, la pestaña Muestras, descargar de un remoto
        # local, compilar y jugar la muestra con el simulador y quitarla. Con AE_TEST_NETWORK=1, AE_TEST_REAL_BUILD=1 y
        # AE_TEST_DEPS_DIR, las demos de verdad desde GitHub hasta su menú: en la QA, lanzando el ejecutable directamente.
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

        # Editor de una raíz: el archivo que ae_add_project deja junto a <proyecto>_editor, su sesión aparte y el
        # arranque con la raíz abierta y sin el gestor, sobre la raíz de prueba Editor/GameRoot y su ae_game_root_editor.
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

        # Vista de juego: el motor en un panel con las escenas de la raíz de prueba, la barra de reproducción, el foco
        # de juego, el cursor, Alt+Enter, el selector y la escena de la sesión. Corre en la carpeta de ae_game_root_editor,
        # con su Content/: el motor lee Content/Config.json del directorio de trabajo antes de main.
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

        # Paneles de los sistemas con el juego Probe: lectura en vivo y cambios por la API pública.
        # También Guardado con confirmación, la barra «Vista» y Ajustes del proyecto.
        # Corre en la carpeta de ae_game_root_editor, como editor.game_view, y deja su Content/ como estaba.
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

        # Editor de niveles con ventana: el recorrido entero de la edición, sobre una copia de Editor/LevelRoot con su juego Isla.
        # Corre en la carpeta de ae_level_root_editor, con su Content/, y deja las copias de ejecución como estaban.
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

        # Prefabs, capas, cámara, marcadores, disparadores y texturas con ventana, sobre otra copia de Editor/LevelRoot y su juego Isla.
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

    # CharacterLab: vive en Tools/CharacterLab y solo existe con el editor, como sus pruebas.
    # ae_characterlab_test(<tema> <Archivo>Tests.cpp [LIBS <bibliotecas>...] [LABELS <etiquetas>...])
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

    # Imagen RGBA, capas y su composición, documento con historial acotado y transacciones, Base64 y textos.
    ae_characterlab_test(document DocumentTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless
    )

    # Borradores: bytes canónicos, lectura estricta con un diagnóstico por causa, nombres y guardado atómico.
    ae_characterlab_test(drafts DraftTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence
    )

    # La sesión con la raíz: proyectos con catálogo, el Character System que lo valida, autoguardado y cambios de raíz.
    ae_characterlab_test(workbench WorkbenchTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )

    # Trazado y selección del editor de dibujo: líneas, formas, pincel, relleno, espejo y transformaciones.
    ae_characterlab_test(raster RasterTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless
    )

    # Herramientas sobre un documento: trazos, formas, relleno, espejo, selección, flotante y portapapeles.
    ae_characterlab_test(painter PainterTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless
    )

    # Paletas (propias, GIMP y.hex) e imágenes PNG de ida y vuelta, también desde la sesión.
    ae_characterlab_test(palettes PaletteTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence
    )

    # Mesa de importación: corte, pivotes con recorte, etiquetas, distribución, borradores, catálogo candidato validado por el
    # Character System y la forma de la hoja de unidades de Plaguefront hasta la composición del motor.
    ae_characterlab_test(import ImportTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )

    # Publicar piezas: versión nueva e inmutable del catálogo, validada por el Character System, y el descriptor cambiado con
    # el protocolo de escritores, con sus conflictos; también la pieza que nace del lienzo. Raíces creadas con ae-project.
    ae_characterlab_test(publish PublishTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_publish_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_publish_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Fábrica de piezas: la pieza por capas con su orden, la vista ensamblada con la definición activa, con
    # variante y canal, y lo hecho reabierto en otra sesión con los mismos bytes.
    ae_characterlab_test(assembly AssemblyTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_assembly_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_assembly_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Ensamblaje de personajes: apariencia y rechazos, dos actores, cobertura y piezas aceptadas en una definición (MINOR).
    ae_characterlab_test(appearance AppearanceTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_appearance_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_appearance_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Apariencias guardadas: slot de SaveManager por proyecto y nombre, reabrir con los mismos bytes y migración explícita.
    ae_characterlab_test(saved SavedTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_saved_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_saved_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Ficha de pieza: identidad, cobertura y dependencias; editar metadatos o arte con el mismo partId, PATCH o MINOR.
    ae_characterlab_test(parts PartTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_parts_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_parts_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Rig en edición: esqueleto, poses y rangos con historial, su borrador en la raíz, la comprobación con el
    # Character System y la publicación como rigs2d, nueva (MINOR) o con el mismo rigId (PATCH o MINOR; quitar es MAJOR).
    ae_characterlab_test(rigs RigTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_rigs_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_rigs_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Piezas sobre el rig: socket y capa de cada fragmento, lo que tapa, el dibujo de cada cuadro y las uniones, que la
    # mesa conserva; las uniones que abre el rig en edición y el adjunto obligatorio u opcional de un slot.
    ae_characterlab_test(rigparts RigPartsTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_rigparts_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_rigparts_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Plantillas de rig: un rig hecho con las operaciones del panel, publicado como plantilla y aplicado
    # a dos definiciones con su cobertura; editar un derivado no toca la plantilla, y otra revisión no es compatible.
    ae_characterlab_test(rigtemplates RigTemplateTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_rigtemplates_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_rigtemplates_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Plantilla de rig a partir de piezas separadas: un dibujo por cuadro, sockets donde se tocan las piezas, capas de
    # cruce donde una pasa por delante de otra y la huella de cada archivo de origen; el motor reproduce cada cuadro píxel a píxel, y su espejo.
    # Con AE_TEST_PIECES_RECIPE lee además una receta de fuera del repositorio.
    ae_characterlab_test(pieces PiecesTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_pieces_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_pieces_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")
    # Línea de tiempo: clips en el borrador del rig, cuadros, marcas, movimiento y pistas por pieza; un
    # personaje de prueba con cinco acciones en ocho vistas, el muestreo del actor frente al de la vista previa, la hoja de contacto y los
    # sabotajes de una rodilla al revés, una unión abierta y un pie que resbala.
    ae_characterlab_test(timeline TimelineTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_timeline_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_timeline_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Plantillas de clip: la caminata del personaje de prueba, guardada como plantilla y derivada en otro personaje
    # compatible; la derivada la reproduce, su cobertura se valida por definición y editarla no toca la plantilla.
    ae_characterlab_test(cliptemplates ClipTemplateTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_cliptemplates_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_cliptemplates_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Biblioteca de recursos: un juego publica un paquete compartido con una pieza y sus plantillas; otros dos insertan la
    # pieza por importación declarada, las plantillas por copia con su procedencia, y una paleta; el paquete se actualiza y cada uno decide.
    ae_characterlab_test(library LibraryTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_library_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_library_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Equipamiento: la linterna montada desde CharacterLab, equipo a mitad de Attack, y arma, escudo, armadura y casco.
    ae_characterlab_test(equipment EquipmentTests.cpp
        LIBS awesome_engine_characterlab_core
        LABELS headless characters
    )
    target_include_directories(ae_characterlab_equipment_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_equipment_tests PRIVATE AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator")

    # Los once pasos: dos juegos minimal@1 con A, B y Common, una versión publicada mientras corre
    # add-part, el registro regenerado y la escena de cada juego en su propio proceso, que solo enlaza el motor (sin CharacterLab).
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

    # Perfiles de perspectiva: las variantes cenital, isométrica y lateral de una familia, hechas con
    # CharacterLab. Cada una con su rig, su definición y su clip; el arte de una no vale en otra; su equipo en cada vista; y la misma escena
    # de juego, que solo enlaza el motor, carga las tres.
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

    # Los maniquíes de prueba del motor: el guion los monta desde cero y el Character System valida sus piezas y
    # sus acciones con las comprobaciones; el lateral con espejo, el de ocho direcciones con sus dos mitades, cada cuadro
    # compuesto, las plantillas del paquete derivadas, los mismos bytes al repetirlo y los del paquete que viaja con el motor.
    ae_characterlab_test(mannequins MannequinTests.cpp
        LIBS awesome_engine_mannequins
        LABELS headless persistence characters
    )
    target_include_directories(ae_characterlab_mannequins_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Editor)
    target_compile_definitions(ae_characterlab_mannequins_tests PRIVATE
        AE_TEST_CATALOG_DIR="${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator"
        AE_TEST_MANNEQUINS_DIR="${PROJECT_SOURCE_DIR}/Tools/CharacterLab/Mannequins"
    )

    # El espacio de trabajo «Personajes» en el editor, con clics publicados en su ventana. Solo en Windows.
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