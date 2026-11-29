cmake_minimum_required(VERSION 3.28)
project(AwesomeEngine CXX)

# Raíz del motor para la herramienta y el módulo de proyectos, aunque el motor llegue por add_subdirectory.
set(AE_ENGINE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

# Se decide al configurar, antes de traer SFML: gobierna SFML Network, su enlace y las fuentes de transporte.
option(AE_ENABLE_LAN "Build the optional LAN transport (SFML Network)" OFF)

# Las pruebas del motor solo se registran en su propio build, no en el de un proyecto que lo consume.
if(PROJECT_IS_TOP_LEVEL)
  include(CTest)
endif()

set(SFML_BUILD_NETWORK ${AE_ENABLE_LAN})
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(SPDLOG_USE_STD_FORMAT ON)
set(TGUI_BACKEND SFML_GRAPHICS)
set(TGUI_BUILD_GUI_BUILDER OFF)

include(FetchContent)
FetchContent_Declare(sfml GIT_REPOSITORY https://github.com/SFML/SFML.git GIT_TAG 3.1.0)
FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz)
FetchContent_Declare(logs URL https://github.com/gabime/spdlog/archive/refs/tags/v1.16.0.tar.gz)
FetchContent_Declare(tgui URL https://github.com/texus/TGUI/archive/refs/tags/v1.13.0.tar.gz)
FetchContent_Declare(magic_enum URL https://github.com/Neargye/magic_enum/archive/refs/tags/v0.9.8.tar.gz)
FetchContent_MakeAvailable(sfml json logs tgui magic_enum)

# Biblioteca del motor: todo Engine/Source salvo el main y las dos fábricas de escenas, que pone cada ejecutable.
file(GLOB_RECURSE AE_ENGINE_SOURCES CONFIGURE_DEPENDS Engine/Source/*.cpp)
list(REMOVE_ITEM AE_ENGINE_SOURCES
  "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Source/Main.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Source/Scene/SceneFactory.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Source/Scene/ProjectSceneFactory.cpp"
)
if(NOT AE_ENABLE_LAN)
  list(FILTER AE_ENGINE_SOURCES EXCLUDE REGEX "/Engine/Source/Network/") # transporte LAN solo con la opción en ON
endif()

add_library(awesome_engine STATIC ${AE_ENGINE_SOURCES})
add_library(AwesomeEngine::Engine ALIAS awesome_engine)
target_include_directories(awesome_engine PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Include")
target_compile_features(awesome_engine PUBLIC cxx_std_20)
target_link_libraries(awesome_engine PUBLIC
  SFML::Graphics SFML::Audio nlohmann_json::nlohmann_json spdlog::spdlog TGUI::TGUI magic_enum::magic_enum)
if(AE_ENABLE_LAN)
  target_link_libraries(awesome_engine PUBLIC SFML::Network)
endif()

# Runner reutilizable: el main con el bucle del motor, compilado una sola vez para cualquier ejecutable.
add_library(awesome_engine_runner OBJECT Engine/Source/Main.cpp)
add_library(AwesomeEngine::Runner ALIAS awesome_engine_runner)
target_link_libraries(awesome_engine_runner PUBLIC awesome_engine)

# Fábrica de los proyectos externos: el menú del motor más las escenas de su registro generado.
add_library(awesome_engine_project_factory OBJECT Engine/Source/Scene/ProjectSceneFactory.cpp)
target_link_libraries(awesome_engine_project_factory PUBLIC awesome_engine)

foreach(target awesome_engine awesome_engine_runner awesome_engine_project_factory)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endif()
endforeach()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND WIN32)
  set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -Wl,--start-group")
  set(CMAKE_CXX_STANDARD_LIBRARIES "${CMAKE_CXX_STANDARD_LIBRARIES} -Wl,--end-group")
endif()

add_subdirectory(Tools/ProjectGenerator)
include(cmake/AwesomeEngineProject.cmake)

if(PROJECT_IS_TOP_LEVEL)
  # Showcase de transición (F4): las nueve demos heredadas, enumeradas sin glob, hasta que F4B las mueva a "demos".
  ae_add_project(AwesomeEngine
    ROOT "${CMAKE_CURRENT_SOURCE_DIR}"
    SHOWCASE
    NO_CONTENT
    SOURCES
      Games/Source/Bounce.cpp
      Games/Source/Breakout.cpp
      Games/Source/Clicker.cpp
      Games/Source/MemoryCard.cpp
      Games/Source/MineSweeper.cpp
      Games/Source/Pong.cpp
      Games/Source/Runner.cpp
      Games/Source/Tetris.cpp
      Games/Source/TicTacToe.cpp
  )

  if(BUILD_TESTING)
    add_subdirectory(Tests)
  endif()
endif()
