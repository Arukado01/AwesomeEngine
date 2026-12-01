# Comprueba que el motor no tiene juegos ni assets ajenos.
if(NOT DEFINED ROOT)
  message(FATAL_ERROR "pass -DROOT=<engine checkout>")
endif()

# El motor no tiene carpeta Games.
file(GLOB_RECURSE games LIST_DIRECTORIES false "${ROOT}/Games/*")
if(games)
  message(FATAL_ERROR "the engine tree contains game files: ${games}")
endif()

# Ninguna ruta del motor contiene la interfaz de CharacterLab.
file(GLOB_RECURSE named LIST_DIRECTORIES false RELATIVE "${ROOT}" "${ROOT}/Engine/*" "${ROOT}/Tools/*" "${ROOT}/cmake/*" "${ROOT}/Content/*" "${ROOT}/Tests/*")
list(FILTER named INCLUDE REGEX "CharacterLab")
list(FILTER named EXCLUDE REGEX "^Tests/Fixtures/")
if(named)
  message(FATAL_ERROR "the engine tree contains CharacterLab sources: ${named}")
endif()

# Solo la base de Content/ del motor.
set(base Config.json Fonts/Relidux.otf Musics/Music.mp3 Sounds/screenshot.mp3 Textures/Background.png Textures/Icon.png Themes/Dark.txt)
file(GLOB_RECURSE content LIST_DIRECTORIES false RELATIVE "${ROOT}/Content" "${ROOT}/Content/*")
set(foreign "")
foreach(item IN LISTS content)
  if(item MATCHES "^(Shaders|Media)/" OR item MATCHES "^(Save\\.json|Screenshots/|Slots/)")
    continue() # shaders y media del motor; Save.json, capturas y slots son archivos locales del usuario
  endif()
  if(NOT item IN_LIST base)
    list(APPEND foreign "${item}")
  endif()
endforeach()
if(foreign)
  message(FATAL_ERROR "Content/ holds files outside the engine base: ${foreign}")
endif()

# Ninguna fuente del motor incluye la cabecera de un juego.
file(GLOB_RECURSE sources LIST_DIRECTORIES false "${ROOT}/Engine/*.h" "${ROOT}/Engine/*.cpp")
list(SORT sources)
set(leaks "")
set(editor_leaks "")
foreach(source IN LISTS sources)
  file(STRINGS "${source}" includes REGEX "#include \"(Types/|Config/)?(Bounce|Breakout|Clicker|MemoryCard|MineSweeper|Pong|Runner|Tetris|TicTacToe)(Types|Config)?\\.h\"")
  if(includes)
    list(APPEND leaks "${source}")
  endif()
  # El motor no incluye nada del editor.
  file(STRINGS "${source}" includes REGEX "#[ \t]*include[ \t]*[<\"]([^>\"]*/)?(Editor/|imgui|imconfig)")
  if(includes)
    list(APPEND editor_leaks "${source}")
  endif()
endforeach()
if(leaks)
  message(FATAL_ERROR "engine sources include game headers: ${leaks}")
endif()
if(editor_leaks)
  message(FATAL_ERROR "engine sources include editor headers: ${editor_leaks}")
endif()

# Los personajes no dependen de juegos ni herramientas.
file(GLOB_RECURSE characters LIST_DIRECTORIES false "${ROOT}/Engine/Include/Graphics/Characters/*" "${ROOT}/Engine/Source/Graphics/Characters/*")
list(SORT characters)
set(character_leaks "")
foreach(source IN LISTS characters)
  file(STRINGS "${source}" includes REGEX "#[ \t]*include[ \t]*[<\"]([^>\"]*/)?(ProjectGenerator/|Games/|CharacterLab)")
  # CharacterAppearance no ve SFML.
  if(source MATCHES "/CharacterAppearance\\.(h|cpp)$")
    file(STRINGS "${source}" sfml REGEX "#[ \t]*include[ \t]*[<\"]SFML/")
    list(APPEND includes ${sfml})
  endif()
  if(includes)
    list(APPEND character_leaks "${source}")
  endif()
endforeach()
if(character_leaks)
  message(FATAL_ERROR "the Character System includes a game, CharacterLab, the project generator or, in its logical core, SFML: ${character_leaks}")
endif()

message(STATUS "engine boundary OK: no game or CharacterLab sources, only base content, no editor headers and a self-contained Character System")
