cmake_minimum_required(VERSION 3.28)
project(AwesomeEngine CXX)

# Raíz del motor, también si llega por add_subdirectory.
set(AE_ENGINE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

# Se decide antes de traer SFML.
option(AE_ENABLE_LAN "Build the optional LAN transport (SFML Network)" OFF)

# El editor solo se compila en el build propio del motor.
option(AE_BUILD_EDITOR "Build the editor tools (fetches Dear ImGui and ImGui-SFML)" ${PROJECT_IS_TOP_LEVEL})

# Las pruebas solo se registran en el build propio del motor.
if(PROJECT_IS_TOP_LEVEL)
  include(CTest)
endif()

set(SFML_BUILD_NETWORK ${AE_ENABLE_LAN})
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(SPDLOG_USE_STD_FORMAT ON)
set(TGUI_BACKEND SFML_GRAPHICS)
set(TGUI_BUILD_GUI_BUILDER OFF)

# Las dependencias bajan por git con su commit fijado.
include(cmake/AwesomeEngineDependencies.cmake)
ae_declare_dependency(sfml https://github.com/SFML/SFML.git 3.1.0 8835b6b955c96fa1ad1278a8dae6f05c4143effc)
ae_declare_dependency(json https://github.com/nlohmann/json.git v3.12.0 55f93686c01528224f448c19128836e7df245f72)
ae_declare_dependency(logs https://github.com/gabime/spdlog.git v1.16.0 486b55554f11c9cccc913e11a87085b2a91f706f)
ae_declare_dependency(tgui https://github.com/texus/TGUI.git v1.13.0 f3c3fafd9c2c8a7e17565fa052ed8cdf4c8499e1)
ae_declare_dependency(magic_enum https://github.com/Neargye/magic_enum.git v0.9.8 1384769c66bd16ec9bb1353f45fe8ec8ccc12dbd)
ae_make_available(sfml json logs tgui magic_enum)

# Declara que FreeType usa HarfBuzz para que el enlace salga bien.
if(TARGET freetype AND TARGET harfbuzz)
  target_link_libraries(freetype PRIVATE harfbuzz)
endif()

# Bloqueo de archivos compartido por el motor y las herramientas.
add_library(ae_file_lock STATIC Engine/Source/Utils/FileLock.cpp)
target_include_directories(ae_file_lock PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Include")
target_compile_features(ae_file_lock PUBLIC cxx_std_20)

# SHA-256 compartido por el motor y ae-project.
add_library(ae_sha256 STATIC Engine/Source/Utils/Sha256.cpp)
target_include_directories(ae_sha256 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Include")
target_compile_features(ae_sha256 PUBLIC cxx_std_20)

# Protocolo de salas, compartido por el motor y ae-rooms.
if(AE_ENABLE_LAN)
  add_library(ae_room_protocol STATIC Engine/Source/Network/RoomProtocol.cpp)
  target_include_directories(ae_room_protocol PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Include")
  target_compile_features(ae_room_protocol PUBLIC cxx_std_20)
  if(MSVC)
    target_compile_options(ae_room_protocol PRIVATE /W4)
  else()
    target_compile_options(ae_room_protocol PRIVATE -Wall -Wextra)
  endif()
endif()

# Biblioteca del motor, sin el main ni la fábrica de escenas.
file(GLOB_RECURSE AE_ENGINE_SOURCES CONFIGURE_DEPENDS Engine/Source/*.cpp)
list(REMOVE_ITEM AE_ENGINE_SOURCES
  "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Source/Main.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Source/Core/RunnerStart.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Source/Scene/ProjectSceneFactory.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Source/Utils/FileLock.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Source/Utils/Sha256.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Source/Network/RoomProtocol.cpp"
)
if(NOT AE_ENABLE_LAN)
  list(FILTER AE_ENGINE_SOURCES EXCLUDE REGEX "/Engine/Source/Network/") # transporte LAN solo con la opción en ON
endif()

add_library(awesome_engine STATIC ${AE_ENGINE_SOURCES})
add_library(AwesomeEngine::Engine ALIAS awesome_engine)
target_include_directories(awesome_engine PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Include")
target_compile_features(awesome_engine PUBLIC cxx_std_20)
target_link_libraries(awesome_engine PUBLIC
  ae_file_lock ae_sha256 SFML::Graphics SFML::Audio nlohmann_json::nlohmann_json spdlog::spdlog TGUI::TGUI magic_enum::magic_enum)
# AE_ENABLE_LAN siempre vale 1 o 0.
if(AE_ENABLE_LAN)
  target_link_libraries(awesome_engine PUBLIC SFML::Network ae_room_protocol)
  target_compile_definitions(awesome_engine PUBLIC AE_ENABLE_LAN=1)
  if(WIN32)
    target_link_libraries(awesome_engine PRIVATE ws2_32) # PortMapping elige la tarjeta de la multidifusión con setsockopt
  endif()
else()
  target_compile_definitions(awesome_engine PUBLIC AE_ENABLE_LAN=0)
endif()

# Runner con el main y el bucle del motor, compilado una vez.
add_library(awesome_engine_runner OBJECT Engine/Source/Main.cpp Engine/Source/Core/RunnerStart.cpp)
add_library(AwesomeEngine::Runner ALIAS awesome_engine_runner)
target_link_libraries(awesome_engine_runner PUBLIC awesome_engine)

# Fábrica de escenas de los proyectos externos.
add_library(awesome_engine_project_factory OBJECT Engine/Source/Scene/ProjectSceneFactory.cpp)
target_link_libraries(awesome_engine_project_factory PUBLIC awesome_engine)

foreach(target ae_file_lock ae_sha256 awesome_engine awesome_engine_runner awesome_engine_project_factory)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endif()
endforeach()

add_subdirectory(Tools/ProjectGenerator)
# Servidor de salas por internet, solo con la red.
if(AE_ENABLE_LAN)
  add_subdirectory(Tools/RoomServer)
endif()
include(cmake/AwesomeEngineProject.cmake)

# Sin la opción no se compila nada del editor.
if(AE_BUILD_EDITOR)
  add_subdirectory(Tools/Editor)
  # CharacterLab, el espacio «Personajes» del editor.
  add_subdirectory(Tools/CharacterLab)
endif()

if(PROJECT_IS_TOP_LEVEL)
  # Ejecutable mínimo del motor, solo con el menú.
  ae_add_project(AwesomeEngine ROOT "${CMAKE_CURRENT_SOURCE_DIR}" NO_CONTENT)

  if(BUILD_TESTING)
    add_subdirectory(Tests)
  endif()
endif()

# Dependencias del editor sin depuración, para que pese menos.
option(AE_DEPENDENCY_DEBUG_INFO "Keep the debug information of SFML, spdlog, TGUI and ImGui-SFML when a project builds the engine with its editor" OFF)
if(NOT PROJECT_IS_TOP_LEVEL AND AE_BUILD_EDITOR AND NOT AE_DEPENDENCY_DEBUG_INFO)
  ae_strip_dependency_debug_info(sfml logs tgui imgui-sfml)
endif()
