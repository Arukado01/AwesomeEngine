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

add_executable(ae_engine_config_tests
    Core/EngineConfigTests.cpp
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
)

target_include_directories(ae_input_manager_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_input_manager_tests PRIVATE cxx_std_20)
target_link_libraries(ae_input_manager_tests PRIVATE SFML::Window)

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
