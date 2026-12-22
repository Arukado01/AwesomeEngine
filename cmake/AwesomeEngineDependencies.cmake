include_guard(GLOBAL)
include(FetchContent)

# Declara una dependencia de git con su etiqueta y su commit.
function(ae_declare_dependency name repository tag commit)
  FetchContent_Declare(${name} GIT_REPOSITORY "${repository}" GIT_TAG "${tag}" GIT_SHALLOW TRUE)
  set_property(GLOBAL PROPERTY AE_DEPENDENCY_TAG_${name} "${tag}")
  set_property(GLOBAL PROPERTY AE_DEPENDENCY_COMMIT_${name} "${commit}")
endfunction()

# Para la configuración si la etiqueta ya no apunta al commit fijado.
function(ae_verify_dependency name)
  get_property(expected GLOBAL PROPERTY AE_DEPENDENCY_COMMIT_${name})
  FetchContent_GetProperties(${name} SOURCE_DIR source)
  if(NOT expected OR NOT source)
    message(FATAL_ERROR "ae_verify_dependency(${name}): declare it with ae_declare_dependency and make it available first")
  endif()
  string(TOUPPER "${name}" upper)
  if(FETCHCONTENT_SOURCE_DIR_${upper})
    message(STATUS "Dependency ${name}: using the sources given in FETCHCONTENT_SOURCE_DIR_${upper}; pinned commit not checked")
    return() # fuentes puestas a mano (trabajo sin conexión): quien las pone responde de su versión
  endif()
  if(NOT EXISTS "${source}/.git")
    message(FATAL_ERROR "Dependency ${name}: ${source} has no git history, so its pinned commit cannot be checked")
  endif()
  find_package(Git QUIET REQUIRED)
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" -C "${source}" rev-parse HEAD
    OUTPUT_VARIABLE actual OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE status ERROR_QUIET)
  if(NOT status EQUAL 0 OR NOT actual STREQUAL expected)
    message(FATAL_ERROR "Dependency ${name}: expected commit ${expected} but ${source} is at '${actual}'. Its tag may have moved: review it before building.")
  endif()
  get_property(tag GLOBAL PROPERTY AE_DEPENDENCY_TAG_${name})
  message(STATUS "Dependency ${name}: ${tag} at its pinned commit ${expected}")
endfunction()

# Descarga las dependencias y comprueba sus commits.
macro(ae_make_available)
  FetchContent_MakeAvailable(${ARGN})
  foreach(_ae_dependency ${ARGN})
    ae_verify_dependency(${_ae_dependency})
  endforeach()
endmacro()

# Los targets de una carpeta y de sus subcarpetas.
function(_ae_targets_below directory out)
  get_property(targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
  get_property(subdirectories DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
  foreach(subdirectory IN LISTS subdirectories)
    _ae_targets_below("${subdirectory}" nested)
    list(APPEND targets ${nested})
  endforeach()
  set(${out} ${targets} PARENT_SCOPE)
endfunction()

# Quita la información de depuración a las dependencias.
function(ae_strip_dependency_debug_info)
  if(MSVC OR NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    return()
  endif()
  foreach(name IN LISTS ARGN)
    FetchContent_GetProperties(${name} SOURCE_DIR source POPULATED populated)
    if(NOT populated OR NOT source)
      message(FATAL_ERROR "ae_strip_dependency_debug_info(${name}): make the dependency available first")
    endif()
    _ae_targets_below("${source}" targets)
    foreach(target IN LISTS targets)
      get_target_property(type ${target} TYPE)
      # Solo targets que compilan, y solo en C y C++.
      if(type MATCHES "^(STATIC_LIBRARY|SHARED_LIBRARY|MODULE_LIBRARY|OBJECT_LIBRARY|EXECUTABLE)$")
        target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:C,CXX>:-g0>)
      endif()
    endforeach()
  endforeach()
endfunction()
