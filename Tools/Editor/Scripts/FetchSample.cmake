# Baja una muestra del manifiesto (Docs 12 §11) a una carpeta de preparación y comprueba su huella. Lo lanza el editor:
#   cmake -DAE_SAMPLE_TYPE=git -DAE_SAMPLE_URL=<url> -DAE_SAMPLE_REF=<etiqueta> -DAE_SAMPLE_COMMIT=<commit>
#         -DAE_SAMPLE_DESTINATION=<carpeta> -P FetchSample.cmake
#   cmake -DAE_SAMPLE_TYPE=archive -DAE_SAMPLE_URL=<url> -DAE_SAMPLE_SHA256=<huella> -DAE_SAMPLE_DESTINATION=<carpeta>
#         [-DAE_SAMPLE_CAINFO=<certificados>] -P FetchSample.cmake
# Cada fallo sale como «AE_SAMPLE_ERROR: <tipo>: <detalle>» (tipos usage, download y verification) y no deja la carpeta.
cmake_minimum_required(VERSION 3.28)

# Un fallo con su tipo, sin dejar nada a medias.
function(ae_sample_fail kind detail)
    if(DEFINED AE_SAMPLE_DESTINATION AND NOT AE_SAMPLE_DESTINATION STREQUAL "")
        file(REMOVE_RECURSE "${AE_SAMPLE_DESTINATION}" "${AE_SAMPLE_DESTINATION}.download")
    endif()
    message(FATAL_ERROR "AE_SAMPLE_ERROR: ${kind}: ${detail}")
endfunction()

# Una huella completa en hexadecimal: 40 cifras para un commit, 64 para un SHA-256.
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
    # La preparación es del editor y la vacía él: si existe, otra descarga la está usando.
    message(FATAL_ERROR "AE_SAMPLE_ERROR: usage: the staging folder already exists: ${AE_SAMPLE_DESTINATION}")
endif()
get_filename_component(parent "${AE_SAMPLE_DESTINATION}" DIRECTORY)
file(MAKE_DIRECTORY "${parent}")

if(AE_SAMPLE_TYPE STREQUAL "git")
    # Nunca una rama: una etiqueta, y el commit que debe dar (la regla de 05 §8.2 para el motor).
    if(NOT AE_SAMPLE_REF)
        message(FATAL_ERROR "AE_SAMPLE_ERROR: usage: a git sample needs AE_SAMPLE_REF")
    endif()
    ae_sample_require_hex(AE_SAMPLE_COMMIT 40)
    find_program(AE_GIT NAMES git)
    if(NOT AE_GIT)
        ae_sample_fail(download "git was not found in PATH")
    endif()
    # Sin preguntar credenciales: un repositorio público no las pide y un error no debe quedarse esperando a nadie.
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
    # La verificación de certificados nunca se apaga (H-21): con un paquete explícito si el CMake no trae el suyo.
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
    # Un archivo publicado suele llevar una carpeta de primer nivel (Demos-1.0.0/): la raíz es lo que hay dentro.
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
