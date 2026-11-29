include_guard(GLOBAL)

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

  # Los archivos del usuario (Save.json, capturas y slots) viven solo en el directorio de ejecución.
  file(GLOB_RECURSE own LIST_DIRECTORIES false RELATIVE "${root}/Content" CONFIGURE_DEPENDS "${root}/Content/*")
  foreach(item IN LISTS own)
    if(item MATCHES "^(Save\\.json|Screenshots/|Slots/)")
      continue()
    endif()
    configure_file("${root}/Content/${item}" "${run}/Content/${item}" COPYONLY)
  endforeach()
endfunction()

# ae_add_project(<target> [ROOT <dir>] [SOURCES <cpp>...] [SHOWCASE] [NO_CONTENT])
# Crea el ejecutable de un proyecto: runner del motor + registro generado + fuentes publicadas en sus descriptores.
function(ae_add_project target)
  cmake_parse_arguments(PARSE_ARGV 1 AE "SHOWCASE;NO_CONTENT" "ROOT" "SOURCES")
  if(AE_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "ae_add_project(${target}): unknown arguments '${AE_UNPARSED_ARGUMENTS}'")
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

  # El showcase conserva su fábrica heredada; un proyecto usa la del motor (menú + registro generado).
  if(AE_SHOWCASE)
    set(factory "${engine}/Engine/Source/Scene/SceneFactory.cpp")
  else()
    set(factory "")
  endif()
  # Las cabeceras generadas son fuentes del target: CMake las produce antes de compilar cualquier CPP del juego.
  add_executable(${target}
    ${factory}
    ${AE_SOURCES}
    ${sources}
    "${generated}/ProjectRegistry.cpp"
    "${generated}/ProjectRegistry.h"
    ${capabilities}
  )
  target_link_libraries(${target} PRIVATE awesome_engine_runner awesome_engine)
  if(NOT AE_SHOWCASE)
    target_link_libraries(${target} PRIVATE awesome_engine_project_factory)
  endif()
  target_include_directories(${target} PRIVATE "${root}/Games/Include" "${generated}")
  target_compile_features(${target} PRIVATE cxx_std_20)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endif()

  if(NOT AE_NO_CONTENT)
    # El ejecutable corre desde su directorio binario, donde vive su Content/ y sus archivos de usuario.
    set_target_properties(${target} PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
      VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    _ae_copy_content("${engine}" "${root}" "${CMAKE_CURRENT_BINARY_DIR}")
  endif()
endfunction()
