# Editor de Awesome Engine: una herramienta separada del runtime. Los ejecutables de juego y ae-project no enlazan nada de esto.

# Marco de ventanas con la versión fijada (D-01). Dear ImGui no trae CMake: sus fuentes las compila ImGui-SFML.
ae_declare_dependency(imgui https://github.com/ocornut/imgui.git v1.91.9b-docking 4806a1924ff6181180bf5e4b8b79ab4394118875)
ae_make_available(imgui)
set(IMGUI_DIR "${imgui_SOURCE_DIR}" CACHE PATH "Dear ImGui sources compiled by ImGui-SFML" FORCE)
set(IMGUI_SFML_FIND_SFML OFF CACHE BOOL "SFML is already a target of this build" FORCE)
ae_declare_dependency(imgui-sfml https://github.com/SFML/imgui-sfml.git v3.0 5e8f8fb857c8f3cff1096bf3e4402c64e3bcf6af)
ae_make_available(imgui-sfml)

# Identidad del motor: el commit de este checkout, leído al configurar. Sin historial de git queda "unknown".
set(AE_ENGINE_COMMIT "unknown")
find_package(Git QUIET)
if(Git_FOUND AND EXISTS "${AE_ENGINE_SOURCE_DIR}/.git")
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" -C "${AE_ENGINE_SOURCE_DIR}" rev-parse --short=7 HEAD
    OUTPUT_VARIABLE commit OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE status ERROR_QUIET)
  if(status EQUAL 0 AND commit MATCHES "^[0-9a-f]+$")
    set(AE_ENGINE_COMMIT "${commit}")
    # Solo lectura y sin bloqueos opcionales: un «+» avisa de que el árbol tiene cambios sin confirmar.
    execute_process(
      COMMAND "${GIT_EXECUTABLE}" -C "${AE_ENGINE_SOURCE_DIR}" --no-optional-locks status --porcelain --untracked-files=no
      OUTPUT_VARIABLE changes OUTPUT_STRIP_TRAILING_WHITESPACE
      RESULT_VARIABLE status ERROR_QUIET)
    if(status EQUAL 0 AND NOT changes STREQUAL "")
      string(APPEND AE_ENGINE_COMMIT "+")
    endif()
  endif()
endif()
message(STATUS "Editor: engine commit ${AE_ENGINE_COMMIT}")

add_library(awesome_engine_editor STATIC
    Source/BuildInfo.cpp
    Source/BuildRunner.cpp
    Source/BuiltinPanels.cpp
    Source/ChildProcess.cpp
    Source/ConsoleLog.cpp
    Source/CreateWizard.cpp
    Source/CursorImage.cpp
    Source/DockLayout.cpp
    Source/Document.cpp
    Source/EditorApp.cpp
    Source/EditorHome.cpp
    Source/EditorInput.cpp
    Source/GameInput.cpp
    Source/GameSession.cpp
    Source/LayoutStore.cpp
    Source/Levels/LevelEdit.cpp
    Source/Levels/LevelEditor.cpp
    Source/Levels/LevelFiles.cpp
    Source/Levels/LevelMath.cpp
    Source/Levels/LevelView.cpp
    Source/MonitorLayout.cpp
    Source/Platform.cpp
    Source/Preferences.cpp
    Source/ProjectManager.cpp
    Source/ProjectStore.cpp
    Source/ProjectView.cpp
    Source/RootActions.cpp
    Source/RootEditor.cpp
    Source/RootEditors.cpp
    Source/ProjectSettings.cpp
    Source/ProjectWindow.cpp
    Source/RootStatus.cpp
    Source/Samples.cpp
    Source/Storage.cpp
    Source/SystemViews.cpp
    Source/UiProbe.cpp
    Source/Widgets.cpp
    Source/Panels/BuildPanel.cpp
    Source/Panels/CatalogPanel.cpp
    Source/Panels/ConsolePanel.cpp
    Source/Panels/GamePanel.cpp
    Source/Panels/LevelInspector.cpp
    Source/Panels/LevelLayersPanel.cpp
    Source/Panels/LevelPanels.cpp
    Source/Panels/LevelPrefabsPanel.cpp
    Source/Panels/LevelViewPanel.cpp
    Source/Panels/PreferencesPanel.cpp
    Source/Panels/ProjectSettingsPanel.cpp
    Source/Panels/RootPanels.cpp
    Source/Panels/SystemPanels.cpp
)
add_library(AwesomeEngine::Editor ALIAS awesome_engine_editor)

# Paneles fuera de la ventana principal: un backend propio sobre la API de Windows. En OFF, el editor de una sola ventana.
if(WIN32)
  set(AE_EDITOR_MULTIVIEWPORT_DEFAULT ON)
else()
  set(AE_EDITOR_MULTIVIEWPORT_DEFAULT OFF)
endif()
option(AE_EDITOR_MULTIVIEWPORT "Let editor panels leave the main window (Windows only)" ${AE_EDITOR_MULTIVIEWPORT_DEFAULT})
if(AE_EDITOR_MULTIVIEWPORT AND NOT WIN32)
  message(WARNING "AE_EDITOR_MULTIVIEWPORT needs Windows: editor panels stay inside the main window")
  set(AE_EDITOR_MULTIVIEWPORT OFF CACHE BOOL "Let editor panels leave the main window (Windows only)" FORCE)
endif()
if(AE_EDITOR_MULTIVIEWPORT)
  target_sources(awesome_engine_editor PRIVATE Source/Viewports.cpp)
  target_compile_definitions(awesome_engine_editor PUBLIC AE_EDITOR_MULTIVIEWPORT=1)
  target_link_libraries(awesome_engine_editor PRIVATE imm32) # composición de texto (IME) en la ventana de cada panel
else()
  target_sources(awesome_engine_editor PRIVATE Source/ViewportsOff.cpp)
  target_compile_definitions(awesome_engine_editor PUBLIC AE_EDITOR_MULTIVIEWPORT=0)
endif()
message(STATUS "Editor: panels can leave the main window: ${AE_EDITOR_MULTIVIEWPORT}")

target_include_directories(awesome_engine_editor
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/Include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Source
)
target_compile_features(awesome_engine_editor PUBLIC cxx_std_20)
# El editor reúne el motor, el núcleo del generador (un solo código para crear y guardar) y el marco de ventanas.
target_link_libraries(awesome_engine_editor PUBLIC awesome_engine ae_project_core ImGui-SFML::ImGui-SFML)

# El commit y la configuración viven en una sola unidad: cambiar de commit no recompila el resto del editor.
# El gestor de proyectos configura cada raíz contra este motor y con las mismas opciones que ae-project.
if(AE_ENABLE_LAN)
  set(_ae_editor_lan ON)
else()
  set(_ae_editor_lan OFF)
endif()
set_property(SOURCE Source/BuildInfo.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    AE_ENGINE_COMMIT="${AE_ENGINE_COMMIT}"
    AE_BUILD_CONFIGURATION="$<CONFIG>"
    AE_EDITOR_ENGINE_DIR="${AE_ENGINE_SOURCE_DIR}"
    AE_EDITOR_BUILD_OPTIONS="AE_ENABLE_LAN=${_ae_editor_lan}"
)

# Runner del editor: su main, compilado una sola vez para AwesomeEditor y para el editor de cada raíz.
# Registra también los paneles de CharacterLab (Tools/CharacterLab): el espacio de trabajo «Personajes» está en todos.
add_library(awesome_engine_editor_runner OBJECT Source/Main.cpp)
add_library(AwesomeEngine::EditorRunner ALIAS awesome_engine_editor_runner)
target_link_libraries(awesome_engine_editor_runner PUBLIC awesome_engine_editor awesome_engine_characterlab)

foreach(target awesome_engine_editor awesome_engine_editor_runner)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /utf-8)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endif()
endforeach()

# Recursos propios del editor (la fuente de interfaz y su licencia): viajan a cada directorio de ejecución de un editor.
set(AE_EDITOR_ASSETS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Assets" CACHE INTERNAL "Editor assets copied next to every editor executable")
function(_ae_copy_editor_assets run)
  file(GLOB_RECURSE assets LIST_DIRECTORIES false RELATIVE "${AE_EDITOR_ASSETS_DIR}" CONFIGURE_DEPENDS "${AE_EDITOR_ASSETS_DIR}/*")
  foreach(item IN LISTS assets)
    configure_file("${AE_EDITOR_ASSETS_DIR}/${item}" "${run}/EditorAssets/${item}" COPYONLY)
  endforeach()
endfunction()

if(PROJECT_IS_TOP_LEVEL)
  # Editor sin escenas de proyecto. Corre desde su directorio, con la base de Content/ copiada: nunca usa el del repositorio.
  set(AE_EDITOR_RUN_DIR "${CMAKE_BINARY_DIR}/Editor" CACHE INTERNAL "Run directory of AwesomeEditor")
  # Sin proyecto: ningún panel de proyecto que añadir.
  add_executable(AwesomeEditor Source/NoProjectPanels.cpp)
  # El runner es el mismo que el del editor de una raíz y nombra la vista de juego: enlaza el motor con un registro vacío.
  target_link_libraries(AwesomeEditor PRIVATE awesome_engine_editor_runner awesome_engine_editor AwesomeEngine_scenes awesome_engine_project_factory)
  if(MSVC)
    target_compile_options(AwesomeEditor PRIVATE /W4 /utf-8)
  else()
    target_compile_options(AwesomeEditor PRIVATE -Wall -Wextra)
  endif()
  set_target_properties(AwesomeEditor PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY "${AE_EDITOR_RUN_DIR}"
      VS_DEBUGGER_WORKING_DIRECTORY "${AE_EDITOR_RUN_DIR}")
  # La carpeta del editor no tiene Content/ propio: solo llega la base del motor.
  _ae_copy_content("${AE_ENGINE_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}" "${AE_EDITOR_RUN_DIR}")
  _ae_copy_editor_assets("${AE_EDITOR_RUN_DIR}")
endif()
