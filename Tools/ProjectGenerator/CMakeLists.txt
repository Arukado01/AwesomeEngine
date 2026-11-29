# Herramienta de autoría ae-project: solo enlaza nlohmann_json. Nunca enlaza el motor, que depende de su salida.
add_library(ae_project_core STATIC
    Source/Catalog.cpp
    Source/Cli.cpp
    Source/Descriptor.cpp
    Source/Diagnostics.cpp
    Source/Files.cpp
    Source/Project.cpp
    Source/Publisher.cpp
    Source/Registry.cpp
    Source/Resolver.cpp
    Source/Sha256.cpp
    Source/Templates.cpp
    Source/Text.cpp
    # El bloqueo de archivos del motor se compila aquí como fuente suelta: no arrastra SFML ni la biblioteca.
    ${AE_ENGINE_SOURCE_DIR}/Engine/Source/Utils/FileLock.cpp
)

target_include_directories(ae_project_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/Include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Source
        ${AE_ENGINE_SOURCE_DIR}/Engine/Include
)

target_compile_features(ae_project_core PUBLIC cxx_std_20)
target_link_libraries(ae_project_core PUBLIC nlohmann_json::nlohmann_json)

if(MSVC)
    target_compile_options(ae_project_core PRIVATE /W4 /utf-8)
else()
    target_compile_options(ae_project_core PRIVATE -Wall -Wextra)
endif()

add_executable(ae-project Source/Main.cpp)
target_link_libraries(ae-project PRIVATE ae_project_core)
if(WIN32)
    target_link_libraries(ae-project PRIVATE shell32) # CommandLineToArgvW: argumentos en UTF-8
endif()

# Catálogo y opciones del build que compila la herramienta: plan y create los usan si no se pasan --catalog/--option.
target_compile_definitions(ae-project PRIVATE
    AE_PROJECT_CATALOG_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    AE_PROJECT_BUILD_OPTIONS="AE_ENABLE_LAN=$<IF:$<BOOL:${AE_ENABLE_LAN}>,ON,OFF>"
)

if(MSVC)
    target_compile_options(ae-project PRIVATE /W4 /utf-8)
else()
    target_compile_options(ae-project PRIVATE -Wall -Wextra)
endif()

# Junto a los ejecutables del build, como en la receta de 05 §5.
set_target_properties(ae-project PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
