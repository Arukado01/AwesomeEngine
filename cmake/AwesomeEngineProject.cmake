include_guard(GLOBAL)

# Las sondas de rendimiento solo se compilan si se piden.
option(AE_PERFORMANCE_PROBES "Build the performance probes: programs that measure a scenario and write its trace, not CTest cases (Windows only)" OFF)

# Enlaza con lld, mucho más rápido que ld.
option(AE_FAST_LINKER "Link the game, the editor and the tests of a project with LLVM's lld when the engine builds its editor and lld is installed (GCC on Windows)" ON)

# Enlaza con lld si está instalado.
function(_ae_fast_linker target)
  if(NOT AE_FAST_LINKER OR NOT TARGET awesome_engine_editor_runner OR NOT WIN32 OR NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    return()
  endif()
  if(AE_LLD_LINKER AND NOT EXISTS "${AE_LLD_LINKER}")
    unset(AE_LLD_LINKER CACHE) # LLVM se desinstaló o se movió desde la última configuración: se busca de nuevo
  endif()
  file(TO_CMAKE_PATH "$ENV{ProgramFiles}/LLVM/bin" llvm)
  find_program(AE_LLD_LINKER NAMES ld.lld PATHS "${llvm}" DOC "LLVM's ld.lld, for the executables of a project that builds its editor")
  if(NOT AE_LLD_LINKER)
    return()
  endif()
  get_property(said GLOBAL PROPERTY _AE_FAST_LINKER_SAID)
  if(NOT said)
    message(STATUS "AE_FAST_LINKER: the project's executables link with ${AE_LLD_LINKER}")
    set_property(GLOBAL PROPERTY _AE_FAST_LINKER_SAID TRUE)
  endif()
  # Pone la carpeta de LLVM delante del PATH solo al enlazar.
  get_filename_component(directory "${AE_LLD_LINKER}" DIRECTORY)
  file(TO_NATIVE_PATH "${directory}" directory)
  set_property(TARGET ${target} PROPERTY CXX_LINKER_LAUNCHER "${CMAKE_COMMAND}" -E env --modify "PATH=path_list_prepend:${directory}" --)
  target_link_options(${target} PRIVATE -fuse-ld=lld)
  set_property(TARGET ${target} PROPERTY AE_LINKER lld) # editor.fast_linker lo compara con la firma del ejecutable
endfunction()

# Los mismos avisos que el motor.
function(_ae_warnings target)
  target_compile_features(${target} PRIVATE cxx_std_20)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endif()
endfunction()

# Falla al configurar y dice qué descriptor y campo están mal.
function(_ae_descriptor_error descriptor field cause)
  message(FATAL_ERROR "${descriptor}: field '${field}': ${cause}")
endfunction()

# Lee los descriptores y devuelve sus fuentes y cabeceras.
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

    # Solo compilan las unidades de los descriptores publicados.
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

# Copia el Content/ del motor y encima el del proyecto.
function(_ae_copy_content engine root run)
  # Solo lo que el motor carga por su cuenta.
  set(base Fonts/Relidux.otf Musics/Music.mp3 Sounds/screenshot.mp3 Textures/Background.png Textures/Icon.png Themes/Dark.txt)
  file(GLOB shaders RELATIVE "${engine}/Content" "${engine}/Content/Shaders/*")
  foreach(item IN LISTS base shaders)
    configure_file("${engine}/Content/${item}" "${run}/Content/${item}" COPYONLY)
  endforeach()
  # Cursor con el logo del motor salvo que haya Cursor.png.
  configure_file("${engine}/Content/Textures/Icon.png" "${run}/Content/Textures/Cursor.png" COPYONLY)

  # Copia el contenido propio sin los datos del jugador.
  file(GLOB_RECURSE own LIST_DIRECTORIES false RELATIVE "${root}/Content" CONFIGURE_DEPENDS "${root}/Content/*")
  foreach(item IN LISTS own)
    if(item MATCHES "^(Save\\.json|Screenshots/|Slots/)" AND NOT item MATCHES "^Slots/character-[^/]+\\.json$")
      continue()
    endif()
    configure_file("${root}/Content/${item}" "${run}/Content/${item}" COPYONLY)
  endforeach()
endfunction()

# Crea el ejecutable de un proyecto y los paneles de su editor.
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
  # Reconfigura al cambiar un descriptor.
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${descriptors})

  # Esta lista obliga a rehacer el registro al retirar un descriptor.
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

  # Genera el registro con ae-project, que no enlaza el motor.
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

  # Escenas y registro, compilados una vez para el juego y sus pruebas.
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

  # Une el runner, la fábrica del motor y las escenas.
  add_executable(${target})
  target_link_libraries(${target} PRIVATE ${target}_scenes awesome_engine_project_factory awesome_engine_runner awesome_engine)
  _ae_fast_linker(${target})

  if(NOT AE_NO_CONTENT)
    # El ejecutable corre desde su carpeta, junto a su Content/.
    set_target_properties(${target} PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
      VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    _ae_copy_content("${engine}" "${root}" "${CMAKE_CURRENT_BINARY_DIR}")
  endif()

  # Editor de la raíz, solo con AE_BUILD_EDITOR.
  if(NOT AE_NO_CONTENT AND TARGET awesome_engine_editor_runner)
    # Paneles que el proyecto añade a su editor.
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
    _ae_fast_linker(${target}_editor)
    # El editor tiene su propia carpeta y su propio Save.json.
    set_target_properties(${target}_editor PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY "${editor}"
      VS_DEBUGGER_WORKING_DIRECTORY "${editor}")
    _ae_copy_content("${engine}" "${root}" "${editor}")
    _ae_copy_editor_assets("${editor}")
    # Raíz que abre el editor, o el gestor si no hay.
    string(REPLACE "\\" "\\\\" root_json "${root}")
    string(REPLACE "\"" "\\\"" root_json "${root_json}")
    file(GENERATE OUTPUT "${editor}/EditorAssets/project.json"
      CONTENT "{\n  \"schemaVersion\": 1,\n  \"root\": \"${root_json}\",\n  \"project\": \"${target}\"\n}\n")
  endif()
endfunction()

# Prueba de un proyecto con sus escenas y su registro.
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
  _ae_fast_linker(${executable})
  add_test(NAME ${name} COMMAND ${executable} WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
  # Separa las etiquetas aunque llegue escapado el punto y coma.
  string(REPLACE "\\;" ";" labels "${AE_LABELS}")
  set_tests_properties(${name} PROPERTIES LABELS "${labels}")
endfunction()

# Sonda de rendimiento de un proyecto, junto a su ejecutable.
function(ae_add_project_probe name)
  cmake_parse_arguments(PARSE_ARGV 1 AE "" "PROJECT" "SOURCES")
  if(AE_UNPARSED_ARGUMENTS OR NOT AE_PROJECT OR NOT AE_SOURCES)
    message(FATAL_ERROR "ae_add_project_probe(${name}): usage is ae_add_project_probe(<target> PROJECT <project> SOURCES <cpp>...)")
  endif()
  if(NOT TARGET ${AE_PROJECT}_scenes)
    message(FATAL_ERROR "ae_add_project_probe(${name}): call ae_add_project(${AE_PROJECT}) first")
  endif()
  if(NOT WIN32)
    message(FATAL_ERROR "ae_add_project_probe(${name}): the probes count what Windows keeps for the process; build them on Windows only")
  endif()
  get_filename_component(engine "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)
  add_executable(${name} ${AE_SOURCES})
  target_link_libraries(${name} PRIVATE ${AE_PROJECT}_scenes awesome_engine_project_factory awesome_engine opengl32 psapi)
  target_include_directories(${name} PRIVATE "${engine}/Tests") # Performance/PerfProbe.h, SceneCycles.h, TestSupport.h y TempWorkspace.h del motor
  _ae_warnings(${name})
endfunction()
