# Baja una muestra a preparación y comprueba su huella.
cmake_minimum_required(VERSION 3.28)

# Un fallo con su tipo, sin dejar nada a medias.
function(ae_sample_fail kind detail)
    if(DEFINED AE_SAMPLE_DESTINATION AND NOT AE_SAMPLE_DESTINATION STREQUAL "")
        file(REMOVE_RECURSE "${AE_SAMPLE_DESTINATION}" "${AE_SAMPLE_DESTINATION}.download")
    endif()
    message(FATAL_ERROR "AE_SAMPLE_ERROR: ${kind}: ${detail}")
endfunction()

# Huella hexadecimal de 40 cifras o 64 para SHA-256.
function(ae_sample_require_hex name length)
    string(LENGTH "${${name}}" actual)
    if(NOT actual EQUAL length OR NOT "${${name}}" MATCHES "^[0-9a-fA-F]+$")
        message(FATAL_ERROR "AE_SAMPLE_ERROR: usage: ${name} must have ${length} hexadecimal digits")
    endif()
endfunction()

foreach(required IN ITEMS AE_SAMPLE_TYPE AE_SAMPLE_URL AE_SAMPLE_DESTINATION)
    if(NOT DEFINED ${required} OR "${${required}}" STREQUAL "")
        message(FATAL_ERROR "AE_SAMPLE_ERROR: usage: ${required} is missing")
    endif()
endforeach()
if(EXISTS "${AE_SAMPLE_DESTINATION}")
    # Si la preparación existe, otra descarga la usa.
    message(FATAL_ERROR "AE_SAMPLE_ERROR: usage: the staging folder already exists: ${AE_SAMPLE_DESTINATION}")
endif()
get_filename_component(parent "${AE_SAMPLE_DESTINATION}" DIRECTORY)
file(MAKE_DIRECTORY "${parent}")

if(AE_SAMPLE_TYPE STREQUAL "git")
    # Una etiqueta con su commit, nunca una rama.
    if(NOT AE_SAMPLE_REF)
        message(FATAL_ERROR "AE_SAMPLE_ERROR: usage: a git sample needs AE_SAMPLE_REF")
    endif()
    ae_sample_require_hex(AE_SAMPLE_COMMIT 40)
    find_program(AE_GIT NAMES git)
    if(NOT AE_GIT)
        ae_sample_fail(download "git was not found in PATH")
    endif()
    # Sin pedir credenciales para no quedarse esperando.
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env GIT_TERMINAL_PROMPT=0 GCM_INTERACTIVE=never
                "${AE_GIT}" -c credential.helper= -c advice.detachedHead=false
                clone --depth 1 --branch "${AE_SAMPLE_REF}" --single-branch "${AE_SAMPLE_URL}" "${AE_SAMPLE_DESTINATION}"
        RESULT_VARIABLE code
        TIMEOUT 1800
    )
    if(NOT code EQUAL 0)
        ae_sample_fail(download "git clone ended with ${code}")
    endif()
    execute_process(
        COMMAND "${AE_GIT}" -C "${AE_SAMPLE_DESTINATION}" rev-parse HEAD
        OUTPUT_VARIABLE commit
        OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE code
    )
    string(TOLOWER "${commit}" commit)
    string(TOLOWER "${AE_SAMPLE_COMMIT}" expected)
    if(NOT code EQUAL 0 OR NOT commit STREQUAL expected)
        ae_sample_fail(verification "expected commit ${expected}, got ${commit}")
    endif()
    message(STATUS "AE_SAMPLE_VERIFIED: commit ${commit}")

elseif(AE_SAMPLE_TYPE STREQUAL "archive")
    ae_sample_require_hex(AE_SAMPLE_SHA256 64)
    set(archive "${AE_SAMPLE_DESTINATION}.download")
    # Siempre verifica certificados, con paquete propio si hace falta.
    set(tls TLS_VERIFY ON)
    if(AE_SAMPLE_CAINFO)
        list(APPEND tls TLS_CAINFO "${AE_SAMPLE_CAINFO}")
    endif()
    file(DOWNLOAD "${AE_SAMPLE_URL}" "${archive}" STATUS status ${tls} INACTIVITY_TIMEOUT 120 TIMEOUT 1800)
    list(GET status 0 code)
    list(GET status 1 text)
    if(NOT code EQUAL 0)
        ae_sample_fail(download "${text}")
    endif()
    file(SHA256 "${archive}" actual)
    string(TOLOWER "${AE_SAMPLE_SHA256}" expected)
    if(NOT actual STREQUAL expected)
        ae_sample_fail(verification "expected SHA-256 ${expected}, got ${actual}")
    endif()
    file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${AE_SAMPLE_DESTINATION}")
    file(REMOVE "${archive}")
    # La raíz es el contenido de la carpeta de primer nivel.
    file(GLOB top LIST_DIRECTORIES true "${AE_SAMPLE_DESTINATION}/*")
    list(LENGTH top count)
    if(count EQUAL 1 AND IS_DIRECTORY "${top}" AND NOT EXISTS "${AE_SAMPLE_DESTINATION}/Games")
        file(RENAME "${top}" "${AE_SAMPLE_DESTINATION}.inner")
        file(REMOVE_RECURSE "${AE_SAMPLE_DESTINATION}")
        file(RENAME "${AE_SAMPLE_DESTINATION}.inner" "${AE_SAMPLE_DESTINATION}")
    endif()
    message(STATUS "AE_SAMPLE_VERIFIED: sha256 ${actual}")

else()
    message(FATAL_ERROR "AE_SAMPLE_ERROR: usage: unknown sample type '${AE_SAMPLE_TYPE}'")
endif()
