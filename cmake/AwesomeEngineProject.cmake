include_guard(GLOBAL)

# Mismo nivel de avisos que el motor en todo lo que compila un proyecto.
function(_ae_warnings target)
  target_compile_features(${target} PRIVATE cxx_std_20)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endif()
endfunction()

# Falla en configure con el descriptor y el campo culpables: ningún CPP dudoso llega a compilarse.
function(_ae_descriptor_error descriptor field cause)
  message(FATAL_ERROR "${descriptor}: field '${field}': ${cause}")
endfunction()

# Lee Games/Projects/*.json y devuelve las fuentes publicadas y las cabeceras de capacidades que generará registry.
function(_ae_read_descriptors root generated out_descriptors out_sources out_capabilities)
  file(GLOB candidates CONFIGURE_DEPENDS "${root}/Games/Projects/*.json")
  list(SORT candidates)
  set(descriptors "")
  set(sources "")
  set(capabilities "")
  foreach(descriptor IN LISTS candidates)
    get_filename_component(name "${descriptor}" NAME)
    if(name MATCHES "^\\." OR IS_DIRECTORY "${descriptor}")
      continue() # bloqueo, diario y preparación de ae-project
    endif()
    list(APPEND descriptors "${descriptor}")
    file(READ "${descriptor}" json)

    string(JSON id ERROR_VARIABLE error GET "${json}" id)
    if(error)
      _ae_descriptor_error("${descriptor}" "id" "${error}")
    endif()
    get_filename_component(stem "${descriptor}" NAME_WLE)
    if(NOT id MATCHES "^[A-Z][A-Za-z0-9]*$")
      _ae_descriptor_error("${descriptor}" "id" "'${id}' must start with an uppercase ASCII letter and contain only letters and digits")
    endif()
    if(NOT id STREQUAL stem)
      _ae_descriptor_error("${descriptor}" "id" "is '${id}' but the file is named '${stem}.json'")
    endif()

    # CPP de entrada canónico: solo las unidades de un descriptor publicado entran en la compilación.
    set(entry "${root}/Games/Source/${id}.cpp")
    if(NOT EXISTS "${entry}")
      _ae_descriptor_error("${descriptor}" "id" "needs Games/Source/${id}.cpp, which does not exist")
    endif()
    list(APPEND sources "${entry}")

    string(JSON parts_type ERROR_VARIABLE missing TYPE "${json}" parts)
    if(NOT missing)
      if(NOT parts_type STREQUAL "ARRAY")
        _ae_descriptor_error("${descriptor}" "parts" "must be a list of part names")
      endif()
      string(JSON count LENGTH "${json}" parts)
      if(count GREATER 0)
        math(EXPR last "${count} - 1")
        foreach(index RANGE ${last})
          string(JSON part GET "${json}" parts ${index})
          if(NOT part MATCHES "^[A-Z][A-Za-z0-9]*$")
            _ae_descriptor_error("${descriptor}" "parts[${index}]" "'${part}' is not a valid part name")
          endif()
          foreach(path "${root}/Games/Include/${id}/${part}.h" "${root}/Games/Source/${id}/${part}.cpp")
            if(NOT EXISTS "${path}")
              _ae_descriptor_error("${descriptor}" "parts[${index}]" "needs ${path}, which does not exist")
            endif()
          endforeach()
          list(APPEND sources "${root}/Games/Source/${id}/${part}.cpp")
        endforeach()
      endif()
    endif()
    list(APPEND capabilities "${generated}/${id}Capabilities.h")
  endforeach()

  set(${out_descriptors} "${descriptors}" PARENT_SCOPE)
  set(${out_sources} "${sources}" PARENT_SCOPE)
  set(${out_capabilities} "${capabilities}" PARENT_SCOPE)
endfunction()

# Copia la base de Content/ del motor al directorio de ejecución y superpone el Content/ del proyecto.
function(_ae_copy_content engine root run)
  # Solo lo que el motor abre por su cuenta: fuente, tema, shaders, icono, fondo, música del menú y sonido de captura.
  set(base Fonts/Relidux.otf Musics/Music.mp3 Sounds/screenshot.mp3 Textures/Background.png Textures/Icon.png Themes/Dark.txt)
  file(GLOB shaders RELATIVE "${engine}/Content" "${engine}/Content/Shaders/*")
  foreach(item IN LISTS base shaders)
    configure_file("${engine}/Content/${item}" "${run}/Content/${item}" COPYONLY)
  endforeach()
  # El cursor del motor es su logo, aparte del icono de la ventana: un proyecto trae su Icon.png sin cambiar el cursor, o su
  # Cursor.png para cambiarlo.
  configure_file("${engine}/Content/Textures/Icon.png" "${run}/Content/Textures/Cursor.png" COPYONLY)

  # Los archivos del usuario (Save.json, capturas y slots) viven solo en el directorio de ejecución.
  file(GLOB_RECURSE own LIST_DIRECTORIES false RELATIVE "${root}/Content" CONFIGURE_DEPENDS "${root}/Content/*")
  foreach(item IN LISTS own)
    if(item MATCHES "^(Save\\.json|Screenshots/|Slots/)")
      continue()
    endif()
    configure_file("${root}/Content/${item}" "${run}/Content/${item}" COPYONLY)
  endforeach()
endfunction()

# ae_add_project(<target> [ROOT <dir>] [SOURCES <cpp>...] [NO_CONTENT] [EDITOR_SOURCES <cpp>... EDITOR_REGISTER <función>])
# Crea el ejecutable de un proyecto: runner del motor + registro generado + fuentes publicadas en sus descriptores.
# EDITOR_SOURCES son paneles que el proyecto aporta a su <target>_editor (R31); EDITOR_REGISTER, la función que los añade.
function(ae_add_project target)
  cmake_parse_arguments(PARSE_ARGV 1 AE "NO_CONTENT" "ROOT;EDITOR_REGISTER" "SOURCES;EDITOR_SOURCES")
  if(AE_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "ae_add_project(${target}): unknown arguments '${AE_UNPARSED_ARGUMENTS}'")
  endif()
  if(AE_EDITOR_SOURCES AND NOT AE_EDITOR_REGISTER)
    message(FATAL_ERROR "ae_add_project(${target}): EDITOR_SOURCES needs EDITOR_REGISTER <function> to add its panels")
  endif()
  if(AE_EDITOR_REGISTER AND NOT AE_EDITOR_REGISTER MATCHES "^[A-Za-z_][A-Za-z0-9_]*$")
    message(FATAL_ERROR "ae_add_project(${target}): EDITOR_REGISTER '${AE_EDITOR_REGISTER}' is not a C++ function name")
  endif()
  if(NOT AE_ROOT)
    set(AE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
  endif()
  get_filename_component(root "${AE_ROOT}" ABSOLUTE)
  get_filename_component(engine "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
  set(generated "${CMAKE_CURRENT_BINARY_DIR}/Generated")

  _ae_read_descriptors("${root}" "${generated}" descriptors sources capabilities)
  # Cambiar parts o el id de un descriptor vuelve a configurar; añadir o quitar uno lo detecta CONFIGURE_DEPENDS.
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${descriptors})

  # Retirar un descriptor no deja ninguna entrada más nueva que el registro: esta lista cambia y lo obliga a rehacerse.
  set(listing "${generated}/descriptors.txt")
  string(JOIN "\n" published ${descriptors})
  set(previous "<none>")
  if(EXISTS "${listing}")
    file(READ "${listing}" previous)
  endif()
  if(NOT previous STREQUAL published)
    file(WRITE "${listing}" "${published}") # solo si cambia (o falta): un configure sin cambios no rehace el registro
  endif()

  file(GLOB_RECURSE catalog CONFIGURE_DEPENDS "${engine}/Tools/ProjectGenerator/Catalog/*.json")
  if(AE_ENABLE_LAN)
    set(lan ON)
  else()
    set(lan OFF)
  endif()

  # Grafo nativo: nlohmann_json -> ae-project -> registro -> ejecutable. La herramienta nunca enlaza el motor.
  add_custom_command(
    OUTPUT
      "${generated}/ProjectRegistry.h"
      "${generated}/ProjectRegistry.cpp"
      ${capabilities}
      "${generated}/registry.stamp"
    COMMAND ae-project registry
      --root "${root}"
      --out "${generated}"
      --catalog "${engine}/Tools/ProjectGenerator"
      --option "AE_ENABLE_LAN=${lan}"
    DEPENDS ae-project "${listing}" ${descriptors} ${catalog}
    COMMENT "ae-project registry for ${target}"
    VERBATIM
  )

  # Escenas y registro en una biblioteca de objetos: el ejecutable y las pruebas del proyecto comparten una sola compilación.
  # Las cabeceras generadas son fuentes del target: CMake las produce antes de compilar cualquier CPP del juego.
  add_library(${target}_scenes OBJECT
    ${AE_SOURCES}
    ${sources}
    "${generated}/ProjectRegistry.cpp"
    "${generated}/ProjectRegistry.h"
    ${capabilities}
  )
  target_include_directories(${target}_scenes PUBLIC "${root}/Games/Include" "${generated}")
  target_link_libraries(${target}_scenes PUBLIC awesome_engine)
  _ae_warnings(${target}_scenes)

  # El ejecutable no compila nada propio: une el runner (main), la fábrica del motor (menú + registro) y las escenas.
  add_executable(${target})
  target_link_libraries(${target} PRIVATE ${target}_scenes awesome_engine_project_factory awesome_engine_runner awesome_engine)

  if(NOT AE_NO_CONTENT)
    # El ejecutable corre desde su directorio binario, donde vive su Content/ y sus archivos de usuario.
    set_target_properties(${target} PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
      VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    _ae_copy_content("${engine}" "${root}" "${CMAKE_CURRENT_BINARY_DIR}")
  endif()

  # Editor de la raíz (Docs 12 §4): solo si el motor se configuró con AE_BUILD_EDITOR, que el gestor activa al abrirla.
  if(NOT AE_NO_CONTENT AND TARGET awesome_engine_editor_runner)
    # Paneles del proyecto (R31): sus fuentes y la función que los añade, aparte del juego, que nunca enlaza el editor.
    set(declare "")
    set(call "")
    if(AE_EDITOR_REGISTER)
      set(declare "void ${AE_EDITOR_REGISTER}(AeEditor::EditorApp &app); // la del proyecto, en sus EDITOR_SOURCES\n\n")
      set(call "    ${AE_EDITOR_REGISTER}(app);\n")
    endif()
    file(GENERATE OUTPUT "${generated}/ProjectPanels.cpp" CONTENT
      "// Generado por ae_add_project: los paneles que ${target} aporta a su editor (R31).\n#include \"Editor/ProjectPanels.h\"\n\n${declare}namespace AeEditor {\n  void AddProjectPanels([[maybe_unused]] EditorApp &app) {\n${call}  }\n} // namespace AeEditor\n")
    add_library(${target}_editor_panels OBJECT "${generated}/ProjectPanels.cpp" ${AE_EDITOR_SOURCES})
    target_link_libraries(${target}_editor_panels PUBLIC ${target}_scenes awesome_engine_editor)
    _ae_warnings(${target}_editor_panels)

    set(editor "${CMAKE_CURRENT_BINARY_DIR}/Editor")
    add_executable(${target}_editor)
    target_link_libraries(${target}_editor PRIVATE ${target}_scenes ${target}_editor_panels awesome_engine_project_factory awesome_engine_editor_runner
                                                   awesome_engine_editor awesome_engine)
    # Su propia carpeta de ejecución: el Save.json de lo que se juega en el editor no es el del juego independiente.
    set_target_properties(${target}_editor PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY "${editor}"
      VS_DEBUGGER_WORKING_DIRECTORY "${editor}")
    _ae_copy_content("${engine}" "${root}" "${editor}")
    _ae_copy_editor_assets("${editor}")
    # El runner del editor lee aquí qué raíz abre; sin este archivo es el gestor de proyectos (AwesomeEditor).
    string(REPLACE "\\" "\\\\" root_json "${root}")
    string(REPLACE "\"" "\\\"" root_json "${root_json}")
    file(GENERATE OUTPUT "${editor}/EditorAssets/project.json"
      CONTENT "{\n  \"schemaVersion\": 1,\n  \"root\": \"${root_json}\",\n  \"project\": \"${target}\"\n}\n")
  endif()
endfunction()

# ae_add_project_test(<name> PROJECT <target> SOURCES <cpp>... [LABELS <label>...])
# Prueba de un proyecto: enlaza sus escenas y su registro (sin el main del runner) y corre desde su directorio de ejecución.
function(ae_add_project_test name)
  cmake_parse_arguments(PARSE_ARGV 1 AE "" "PROJECT" "SOURCES;LABELS")
  if(AE_UNPARSED_ARGUMENTS OR NOT AE_PROJECT OR NOT AE_SOURCES)
    message(FATAL_ERROR "ae_add_project_test(${name}): usage is ae_add_project_test(<name> PROJECT <target> SOURCES <cpp>...)")
  endif()
  if(NOT TARGET ${AE_PROJECT}_scenes)
    message(FATAL_ERROR "ae_add_project_test(${name}): call ae_add_project(${AE_PROJECT}) first")
  endif()
  get_filename_component(engine "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
  string(REPLACE "." "_" executable "${name}")
  add_executable(${executable} ${AE_SOURCES})
  target_link_libraries(${executable} PRIVATE ${AE_PROJECT}_scenes)
  target_include_directories(${executable} PRIVATE "${engine}/Tests") # TestSupport.h y TempWorkspace.h del motor
  _ae_warnings(${executable})
  add_test(NAME ${name} COMMAND ${executable} WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
  set_tests_properties(${name} PROPERTIES LABELS "${AE_LABELS}")
endfunction()
