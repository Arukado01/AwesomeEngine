include_guard(GLOBAL)
include(FetchContent)

# Declara una dependencia que se baja por git con su etiqueta y recuerda el commit al que debe apuntar esa etiqueta.
function(ae_declare_dependency name repository tag commit)
  FetchContent_Declare(${name} GIT_REPOSITORY "${repository}" GIT_TAG "${tag}" GIT_SHALLOW TRUE)
  set_property(GLOBAL PROPERTY AE_DEPENDENCY_TAG_${name} "${tag}")
  set_property(GLOBAL PROPERTY AE_DEPENDENCY_COMMIT_${name} "${commit}")
endfunction()

# Tras la descarga: si la etiqueta ya no apunta al commit fijado, la configuración se detiene antes de compilar nada.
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

# Descarga las dependencias declaradas y comprueba el commit de cada una. Es una macro: deja visibles los <nombre>_SOURCE_DIR.
macro(ae_make_available)
  FetchContent_MakeAvailable(${ARGN})
  foreach(_ae_dependency ${ARGN})
    ae_verify_dependency(${_ae_dependency})
  endforeach()
endmacro()
