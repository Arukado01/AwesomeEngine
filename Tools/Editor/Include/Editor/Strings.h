#pragma once

// Textos de la interfaz en una tabla, solo Latin-1.
#define AE_EDITOR_STRINGS(X)                                                                          \
  X(WINDOW_TITLE, "Awesome Engine · Editor")                                                          \
  /* Barra de menús */                                                                                \
  X(MENU_FILE, "Archivo")                                                                             \
  X(FILE_PROJECTS, "Proyectos...")                                                                    \
  X(FILE_NEW_PROJECT, "Nuevo proyecto...")                                                            \
  X(FILE_OPEN_GAME, "Abrir juego...")                                                                 \
  X(FILE_EXIT, "Salir")                                                                               \
  X(MENU_EDIT, "Editar")                                                                              \
  X(EDIT_PREFERENCES, "Preferencias")                                                                 \
  X(MENU_WINDOW, "Ventana")                                                                           \
  X(WINDOW_SAVE_LAYOUT, "Guardar distribución como...")                                               \
  X(WINDOW_LOAD_LAYOUT, "Cargar distribución")                                                        \
  X(WINDOW_NO_LAYOUTS, "No hay distribuciones guardadas")                                             \
  X(WINDOW_RESET_LAYOUT, "Restablecer la distribución predeterminada")                                \
  X(WINDOW_WORKSPACE, "Espacio de trabajo")                                                           \
  X(WORKSPACE_GENERAL, "General")                                                                     \
  X(WORKSPACE_DEBUG, "Depuración")                                                                    \
  X(WORKSPACE_CHARACTERS, "Personajes")                                                               \
  X(WORKSPACE_GENERAL_HINT, "El juego de la raíz: su vista, el Explorador, Contenido, Detalles y Compilación.") \
  X(WORKSPACE_DEBUG_HINT, "El juego con sus paneles de diagnóstico: tiempo, entrada, audio, guardado y rendimiento.") \
  X(WORKSPACE_CHARACTERS_HINT, "Character Lab: los personajes, sus capas y colores, la importación y la vista previa.") \
  X(WORKSPACE_LEVELS_HINT, "El editor de niveles: la vista del nivel, la Jerarquía, el Inspector, las capas y los prefabs.") \
  X(WORKSPACE_RESETS, "Al cambiar, sus paneles se abren en su distribución predeterminada.")          \
  X(WINDOW_PANELS, "Paneles")                                                                         \
  X(PANELS_GAME, "Juego")                                                                             \
  X(PANELS_OTHER, "Otros")                                                                            \
  X(WINDOW_LAYOUT, "Distribución")                                                                    \
  X(LAYOUT_DAMAGED, "%s (dañada)")                                                                    \
  X(MENU_PROJECT, "Proyecto")                                                                         \
  X(PROJECT_SHOW_IN_FOLDER, "Mostrar en carpeta")                                                     \
  X(PROJECT_SETTINGS, "Ajustes del proyecto")                                                         \
  X(MENU_BUILD, "Compilar")                                                                           \
  X(BUILD_BUILD, "Compilar el juego")                                                                 \
  X(BUILD_REOPEN, "Compilar y reabrir")                                                               \
  X(BUILD_PLAY_SEPARATE, "Jugar en ventana aparte")                                                   \
  X(MENU_TOOLS, "Herramientas")                                                                       \
  X(TOOLS_CATALOG, "Catálogo")                                                                        \
  X(TOOLS_OPEN_HOME, "Abrir la carpeta del editor")                                                   \
  X(MENU_HELP, "Ayuda")                                                                               \
  X(HELP_ABOUT, "Acerca de Awesome Engine")                                                           \
  X(SOON, "Próximamente")                                                                             \
  /* Paneles */                                                                                       \
  X(PANEL_CONSOLE, "Consola")                                                                         \
  X(PANEL_PREFERENCES, "Preferencias")                                                                \
  X(CONSOLE_LEVEL_ALL, "Todo")                                                                        \
  X(CONSOLE_LEVEL_INFO, "Información")                                                                \
  X(CONSOLE_LEVEL_WARNING, "Avisos")                                                                  \
  X(CONSOLE_LEVEL_ERROR, "Errores")                                                                   \
  X(CONSOLE_FILTER_HINT, "Filtrar por texto")                                                         \
  X(CONSOLE_CLEAR, "Limpiar")                                                                         \
  X(CONSOLE_COPY, "Copiar")                                                                           \
  X(CONSOLE_FOLLOW, "Seguir el final")                                                                \
  X(CONSOLE_COUNT, "%d de %d mensajes")                                                               \
  X(PREFERENCES_TEXT_SCALE, "Escala del texto")                                                       \
  X(PREFERENCES_TEXT_SCALE_HELP, "Cambia el tamaño del texto y del cursor. Se aplica al soltar.")     \
  X(PREFERENCES_DEFAULTS, "Valores por defecto")                                                      \
  X(PREFERENCES_HOME, "Carpeta del editor")                                                           \
  X(PREFERENCES_NO_HOME, "Sin carpeta del editor: las preferencias y las distribuciones no se guardan.") \
  /* Distribuciones */                                                                                \
  X(LAYOUT_SAVE_TITLE, "Guardar distribución")                                                        \
  X(LAYOUT_NAME, "Nombre")                                                                            \
  X(LAYOUT_SAVE, "Guardar")                                                                           \
  X(LAYOUT_REPLACE, "Sustituir")                                                                      \
  X(LAYOUT_EXISTS, "Ya existe una distribución con ese nombre: se sustituirá.")                       \
  X(LAYOUT_NAME_EMPTY, "Escribe un nombre.")                                                          \
  X(LAYOUT_NAME_TOO_LONG, "El nombre admite hasta 48 caracteres.")                                    \
  X(LAYOUT_NAME_INVALID, "El nombre tiene caracteres que no se admiten.")                             \
  X(LAYOUT_NOT_SAVED, "No se pudo guardar. El motivo está en la Consola.")                            \
  X(CANCEL, "Cancelar")                                                                               \
  X(CLOSE, "Cerrar")                                                                                  \
  /* Acerca de */                                                                                     \
  X(ABOUT_TITLE, "Acerca de")                                                                         \
  X(ABOUT_PRODUCT, "Awesome Engine · Editor")                                                         \
  X(ABOUT_COMMIT, "Commit del motor: %s")                                                             \
  X(ABOUT_CONFIGURATION, "Configuración: %s")                                                         \
  X(ABOUT_LIBRARIES, "Bibliotecas")                                                                   \
  X(ABOUT_FONTS, "Fuentes")                                                                           \
  X(ABOUT_FONT_TITLES, "Relidux: menús, pestañas y títulos. Es la fuente del motor.")                 \
  X(ABOUT_FONT_CONTENT, "Roboto Medium: contenido de los paneles. Apache License 2.0.")               \
  /* Barra de estado y área central */                                                                \
  X(STATUS_NO_PROJECT, "Sin proyecto abierto")                                                        \
  X(STATUS_PROJECT, "Proyecto: %s")                                                                   \
  X(CENTER_ROOT_GAME, "El juego de «%s» se ve y se juega en el editor de la raíz, en su propia ventana.") \
  X(CENTER_OPEN_ROOT_EDITOR, "Abrir el editor de «%s»")                                               \
  X(STATUS_ENGINE, "Motor %s")                                                                        \
  X(STATUS_FRAME, "%s ms")                                                                            \
  X(WINDOW_TITLE_PROJECT, "Awesome Engine · %s")                                                      \
  /* Gestor de proyectos (4C.2) */                                                                    \
  X(PROJECTS_TITLE, "Awesome Engine · Proyectos")                                                     \
  X(PROJECTS_TAB_RECENT, "Recientes")                                                                 \
  X(PROJECTS_TAB_NEW, "Nuevo proyecto")                                                               \
  X(PROJECTS_TAB_SAMPLES, "Muestras")                                                                 \
  X(PROJECTS_EMPTY, "Todavía no hay raíces. Crea una en «Nuevo proyecto» o añade una que ya tengas.") \
  X(PROJECTS_COLUMN_NAME, "Nombre")                                                                   \
  X(PROJECTS_COLUMN_STATE, "Estado")                                                                  \
  X(PROJECTS_COLUMN_GAMES, "Juegos")                                                                  \
  X(PROJECTS_COLUMN_OPENED, "Última apertura")                                                        \
  X(PROJECTS_NEVER, "Nunca")                                                                          \
  X(STATE_READY, "Lista para abrir")                                                                  \
  X(STATE_NOT_BUILT, "Sin compilar")                                                                  \
  X(STATE_OTHER_ENGINE, "Motor distinto")                                                             \
  X(STATE_ERRORS, "Con errores")                                                                      \
  X(STATE_MISSING, "Ruta ausente")                                                                    \
  X(PROJECTS_OPEN, "Abrir")                                                                           \
  X(PROJECTS_SHOW_FOLDER, "Mostrar en carpeta")                                                       \
  X(PROJECTS_ADD_GAME, "Añadir un juego...")                                                          \
  /* Eliminar sin perder nada (4C.3, Docs 12 §9) */                                                    \
  X(PROJECTS_REMOVE, "Quitar de la lista")                                                            \
  X(PROJECTS_CLEAN, "Limpiar la compilación...")                                                      \
  X(PROJECTS_DELETE, "Eliminar del disco...")                                                         \
  X(REMOVE_TITLE, "Quitar de la lista")                                                               \
  X(REMOVE_TEXT, "«%s» sale de la lista del gestor. Su carpeta no se toca: puedes volver a añadirla con «Añadir».") \
  X(REMOVE_CONFIRM, "Quitar")                                                                         \
  X(REMOVE_DONE, "«%s» ya no está en la lista; su carpeta sigue en el disco.")                         \
  X(CLEAN_TITLE, "Limpiar la compilación")                                                            \
  X(CLEAN_TEXT, "Se borra la carpeta de compilación de «%s». Se vuelve a crear al compilar.")           \
  X(CLEAN_KEEP, "Se conservan los archivos del jugador (%d):")                                        \
  X(CLEAN_KEEP_NONE, "No hay archivos del jugador que conservar (Save.json, slots ni capturas).")       \
  X(CLEAN_CONFIRM, "Limpiar")                                                                         \
  X(CLEAN_DONE, "Compilación limpiada; se conservaron %d archivos del jugador.")                       \
  X(CLEAN_NOTHING, "La raíz no tiene carpeta de compilación: no hay nada que limpiar.")                \
  X(CLEAN_IN_USE, "La compilación está en uso (un juego o un editor abierto desde ella): ciérralo y vuelve a intentarlo. No se borró nada.") \
  X(CLEAN_FAILED, "No se pudo limpiar del todo:")                                                     \
  X(DELETE_TITLE, "Eliminar del disco")                                                               \
  X(DELETE_REFUSED, "No se puede eliminar «%s»:")                                                     \
  X(DELETE_TEXT, "La carpeta entera va a la papelera de Windows, de donde se puede restaurar:")       \
  X(DELETE_TYPE, "Para confirmar, escribe el nombre del proyecto: %s")                                \
  X(DELETE_CONFIRM, "Eliminar")                                                                       \
  X(DELETE_DONE, "«%s» está en la papelera de Windows y ya no está en la lista.")                       \
  X(DELETE_FAILED, "No se eliminó:")                                                                  \
  X(GIT_CHANGES, "Es un repositorio Git con %d cambios sin confirmar.")                               \
  X(GIT_NO_REMOTE, "Es un repositorio Git sin remoto: lo que no esté copiado en otro sitio se perderá al vaciar la papelera.") \
  X(GUARD_NOT_LISTED, "No está en la lista del gestor.")                                              \
  X(GUARD_MISSING, "La carpeta no existe.")                                                           \
  X(GUARD_NOT_ROOT, "No es una raíz de proyecto: le falta CMakeLists.txt o un descriptor en Games/Projects/.") \
  X(GUARD_ENGINE, "Es, contiene o está dentro del motor en uso: %s")                                  \
  X(GUARD_EDITOR_HOME, "Es, contiene o está dentro de la carpeta del editor: %s")                     \
  X(GUARD_PROJECTS, "Es o contiene la carpeta de proyectos: %s")                                      \
  X(GUARD_USER, "Es o contiene la carpeta del usuario: %s")                                           \
  X(GUARD_DRIVE, "Es la raíz de una unidad.")                                                         \
  X(GUARD_OTHER_ROOT, "Contiene otra raíz de la lista: %s")                                           \
  X(GUARD_LINK, "Es un enlace o un punto de montaje.")                                                \
  X(GUARD_LINK_INSIDE, "Contiene un enlace o un punto de montaje (%s): quítalo antes; el editor no los sigue.") \
  X(GUARD_OPEN, "La tiene abierta un editor: ciérralo antes. Si es la ventana del editor de este gestor, «Abrir el editor sin proyecto» la suelta.") \
  X(GUARD_NO_BIN, "Su unidad no tiene papelera: bórrala a mano desde «Mostrar en carpeta».")           \
  X(GUARD_BUILDING, "Hay una compilación en curso sobre ella: espera a que termine o cancélala.")       \
  /* Compilar y ejecutar (4C.4, Docs 12 §10) */                                                        \
  X(PROJECTS_BUILD, "Compilar")                                                                       \
  X(PROJECTS_PLAY, "Jugar")                                                                           \
  X(PANEL_BUILD, "Compilación")                                                                       \
  X(BUILD_CONFIGURE, "Configurar")                                                                    \
  X(BUILD_COMPILE, "Compilar")                                                                        \
  X(BUILD_TEST, "Pruebas")                                                                            \
  X(BUILD_STOP_GAME, "Cerrar el juego")                                                               \
  X(BUILD_CANCEL, "Cancelar")                                                                         \
  X(BUILD_RUNNING, "En curso: %s")                                                                    \
  X(BUILD_SUCCEEDED, "%s: terminado.")                                                                \
  X(BUILD_FAILED, "%s: falló (código %d).")                                                           \
  X(BUILD_CANCELLED, "%s: cancelado; no queda ningún proceso suyo.")                                   \
  X(BUILD_BUSY, "Ya hay una compilación en curso en este editor: espera a que termine o cancélala.")    \
  X(BUILD_LOCKED, "Otra compilación, quizá de otro editor, usa %s: espera a que termine.")             \
  X(BUILD_MISSING_TOOLS, "Falta en PATH: %s. Requisito del README: CMake 3.28 o posterior, Ninja y un compilador con C++20 en PATH, y Git para la primera descarga de las dependencias.") \
  X(BUILD_NOTHING_TO_PLAY, "No hay ejecutable en %s: compila primero.")                               \
  X(BUILD_CANNOT_START, "El sistema no pudo lanzar el proceso.")                                      \
  X(BUILD_GAME_RUNNING, "El juego está abierto en su ventana.")                                       \
  X(BUILD_DIAGNOSTICS, "Errores y avisos (%d)")                                                       \
  X(BUILD_OUTPUT, "Salida")                                                                           \
  X(BUILD_IDLE, "Configura o compila la raíz abierta. La primera vez también se compila el motor: tarda unos minutos.") \
  X(BUILD_ACTION_CONFIGURE, "Configurar")                                                             \
  X(BUILD_ACTION_BUILD, "Compilar")                                                                   \
  X(BUILD_ACTION_TEST, "Pruebas")                                                                     \
  X(BUILD_ACTION_EDITOR, "Preparar el editor")                                                        \
  X(PROJECTS_REFRESH, "Actualizar")                                                                   \
  X(PROJECTS_ADD_EXISTING, "Añadir una raíz existente")                                               \
  X(PROJECTS_ADD_FOLDER_HINT, "Carpeta de la raíz")                                                   \
  X(PROJECTS_BROWSE, "Examinar...")                                                                   \
  X(PROJECTS_ADD, "Añadir")                                                                           \
  X(PROJECTS_ADDED, "Se añadió %s.")                                                                  \
  X(PROJECTS_ADDED_WITH_ERRORS, "Se añadió %s, pero tiene errores y no se puede abrir: %s")           \
  X(PROJECTS_NOT_FOUND, "La carpeta no existe: %s")                                                   \
  X(PROJECTS_NOT_A_ROOT, "No es una raíz de proyectos: %s")                                           \
  X(PROJECTS_ALREADY, "Ya está en la lista: %s")                                                      \
  X(PROJECTS_STORE_FAILED, "No se pudo guardar la lista: %s")                                         \
  X(PROJECTS_OPEN_EMPTY, "Abrir el editor sin proyecto")                                              \
  X(PROJECTS_GAMES_OF, "Juegos")                                                                      \
  X(PROJECTS_HIDDEN_GAME, "(sin botón en el menú)")                                                   \
  X(PROJECTS_NO_CATALOG, "El catálogo del generador no se pudo cargar: %s")                           \
  X(PROJECTS_FOLDER_LABEL, "Carpeta de proyectos")                                                    \
  X(PROJECTS_FOLDER_FIRST, "Las raíces nuevas se crean aquí. Puedes elegir otra ahora o más tarde.")  \
  X(PROJECTS_FOLDER_KEEP, "Usar esta carpeta")                                                        \
  /* Muestras opcionales (4C.5, Docs 12 §11) */                                                        \
  X(SAMPLES_OFFER_TEXT, "Nueve juegos de ejemplo (unos %d MB). No vienen con el motor: se descargan solo si lo pides y se comprueban antes de instalarse.") \
  X(SAMPLES_DOWNLOAD, "Descargar")                                                                    \
  X(SAMPLES_LATER, "Ahora no")                                                                        \
  X(SAMPLES_NEVER, "No volver a preguntar")                                                           \
  X(SAMPLES_INTRO, "Juegos de ejemplo publicados aparte del motor. Antes de instalarse se comprueban contra la huella fijada en el manifiesto.") \
  X(SAMPLES_SIZE, "Unos %d MB.")                                                                      \
  X(SAMPLES_SOURCE_GIT, "Origen: %s, etiqueta %s (commit %.7s).")                                     \
  X(SAMPLES_SOURCE_ARCHIVE, "Origen: %s (SHA-256 %.12s...).")                                         \
  X(SAMPLES_SOURCE_PATH, "Origen: la carpeta local %s.")                                              \
  X(SAMPLES_TARGET, "Se instalará en %s.")                                                            \
  X(SAMPLES_INSTALLED, "Instalada en %s.")                                                            \
  X(SAMPLES_RUNNING, "Descargando y comprobando...")                                                  \
  X(SAMPLES_DONE, "Instalada y añadida a Recientes: ya se puede abrir, compilar y jugar.")            \
  X(SAMPLES_CANCELLED, "Descarga cancelada: no quedó nada a medias.")                                 \
  X(SAMPLES_FAILED_DOWNLOAD, "La descarga falló y no se instaló nada: %s")                            \
  X(SAMPLES_FAILED_VERIFY, "Lo descargado no coincide con la huella del manifiesto: se borró y no se instaló nada (%s).") \
  X(SAMPLES_FAILED_INVALID, "Lo descargado no es una raíz válida: se borró y no se instaló nada (%s).") \
  X(SAMPLES_FAILED_OCCUPIED, "La carpeta de destino ya existe y no se toca: %s. Quítala o elige otra carpeta de proyectos.") \
  X(SAMPLES_FAILED_TOOLS, "Falta en PATH: %s. Para descargar las muestras hacen falta CMake y Git (README, Requisitos).") \
  X(SAMPLES_FAILED_START, "No se pudo empezar la descarga: %s")                                       \
  X(SAMPLES_FAILED_REGISTER, "No se pudo añadir a la lista, así que se quitó: %s")                    \
  X(SAMPLES_NO_MANIFEST, "No se pudo leer el manifiesto de muestras: %s")                             \
  X(SAMPLES_NONE, "El manifiesto no ofrece ninguna muestra.")                                         \
  X(SAMPLES_OPEN, "Abrir")                                                                            \
  X(SAMPLES_REMOVE, "Quitar...")                                                                      \
  X(SAMPLES_CANCEL, "Cancelar la descarga")                                                           \
  X(PROJECTS_SAMPLE_TAG, "(muestra)")                                                                 \
  /* Asistente «Nuevo proyecto» */                                                                    \
  X(WIZARD_STEP, "Paso %d de %d: %s")                                                                 \
  X(WIZARD_STEP_LOCATION, "Ubicación y nombre")                                                       \
  X(WIZARD_STEP_PROFILE, "Perfil")                                                                    \
  X(WIZARD_STEP_CAPABILITIES, "Capacidades")                                                          \
  X(WIZARD_STEP_MENU, "Menú")                                                                         \
  X(WIZARD_STEP_PARTS, "Partes")                                                                      \
  X(WIZARD_STEP_PLAN, "Plan")                                                                         \
  X(WIZARD_NEW_ROOT, "Raíz nueva")                                                                    \
  X(WIZARD_EXISTING_ROOT, "Añadir un juego a una raíz de la lista")                                   \
  X(WIZARD_ROOT_NAME, "Nombre de la raíz")                                                            \
  X(WIZARD_ROOT_PATH, "Se creará en %s")                                                              \
  X(WIZARD_PROJECT_NAME, "Proyecto de CMake")                                                         \
  X(WIZARD_PROJECT_HELP, "Nombre del ejecutable de la raíz. Vacío: el ID del juego.")                 \
  X(WIZARD_ROOT_LIST, "Raíz")                                                                         \
  X(WIZARD_ID, "ID del juego")                                                                        \
  X(WIZARD_ID_HELP, "Es la escena, el namespace y el nombre de sus archivos: letras y números, empezando por mayúscula.") \
  X(WIZARD_PROFILE_PLANNED, "Llega en la fase %s")                                                    \
  X(WIZARD_ALWAYS, "Siempre incluidas: %s")                                                           \
  X(WIZARD_DEFAULT_ON, "(activa por defecto)")                                                        \
  X(WIZARD_MENU_TITLE, "Título del botón")                                                            \
  X(WIZARD_MENU_CONTROLS, "Controles")                                                                \
  X(WIZARD_MENU_CONTROLS_HELP, "Vacío: la ayuda que trae la plantilla del perfil.")                   \
  X(WIZARD_MENU_ORDER, "Posición en el menú")                                                         \
  X(WIZARD_MENU_ORDER_HELP, "0: detrás de los que tienen posición, por ID.")                          \
  X(WIZARD_MENU_VISIBLE, "Mostrar en el menú")                                                        \
  X(WIZARD_PART_NAME, "Nombre de la parte")                                                           \
  X(WIZARD_PART_ADD, "Añadir parte")                                                                  \
  X(WIZARD_PART_REMOVE, "Quitar")                                                                     \
  X(WIZARD_PARTS_HELP, "Cada parte es un par de archivos auxiliares: Games/Include/<ID>/<Parte>.h y Games/Source/<ID>/<Parte>.cpp.") \
  X(WIZARD_NO_PARTS, "Sin partes.")                                                                   \
  X(WIZARD_PLAN_CAPABILITIES, "Capacidades, en orden de dependencias")                                \
  X(WIZARD_PLAN_FILES, "Archivos")                                                                    \
  X(WIZARD_PLAN_CONFLICTS, "No se puede crear todavía. No se escribirá nada hasta resolverlo:")       \
  X(WIZARD_PLAN_COMPLETE, "Ya está creado: no hay nada que publicar.")                                \
  X(WIZARD_PLAN_RECOVERING, "Hay un intento anterior a medias: se publicará solo lo que falta.")      \
  X(FILE_STATUS_NEW, "nuevo")                                                                         \
  X(FILE_STATUS_KEPT, "se respeta")                                                                   \
  X(FILE_STATUS_PUBLISHED, "ya publicado")                                                            \
  X(FILE_STATUS_UNCHANGED, "sin cambios")                                                             \
  X(FILE_STATUS_CONFLICT, "conflicto")                                                                \
  X(WIZARD_BACK, "Atrás")                                                                             \
  X(WIZARD_NEXT, "Siguiente")                                                                         \
  X(WIZARD_CREATE, "Crear")                                                                           \
  X(WIZARD_CREATED, "Creado %s en %s.")                                                               \
  X(WIZARD_NOT_CREATED, "No se creó: %s")                                                             \
  X(WIZARD_START_OVER, "Crear otro")                                                                  \
  /* Raíz abierta (4C.2B) */                                                                          \
  X(ROOT_NONE, "Sin raíz abierta. Ábrela desde Archivo > Proyectos.")                                 \
  X(STATUS_GAME, "· Juego: %s")                                                                       \
  X(OPEN_GAME_TITLE, "Abrir juego")                                                                   \
  X(PANEL_EXPLORER, "Explorador")                                                                     \
  X(PANEL_CONTENT, "Contenido")                                                                       \
  X(PANEL_DETAILS, "Detalles")                                                                        \
  X(EXPLORER_COMMON, "Comunes de la raíz")                                                            \
  X(EXPLORER_LINKS, "Enlaces (no se siguen)")                                                         \
  X(EXPLORER_ENGINE, "Base del motor (solo lectura)")                                                 \
  X(EXPLORER_TRASH, "Juegos retirados")                                                               \
  X(EXPLORER_TRASH_INTERRUPTED, "(retirada a medias)")                                                \
  X(TRASH_RESTORE, "Restaurar")                                                                       \
  X(TRASH_FINISH, "Terminar de retirar")                                                              \
  X(TRASH_RESTORED, "«%s» volvió a la raíz.")                                                         \
  X(FILE_DESCRIPTOR, "[descriptor]")                                                                  \
  X(FILE_SOURCE, "[fuente]")                                                                          \
  X(FILE_PART, "[par]")                                                                               \
  X(FILE_GAME, "[archivo]")                                                                           \
  X(FILE_ASSET, "[asset]")                                                                            \
  X(FILE_COMMON, "[común]")                                                                           \
  X(ASSET_TEXTURE, "Textura")                                                                         \
  X(ASSET_SOUND, "Sonido")                                                                            \
  X(ASSET_MUSIC, "Música")                                                                            \
  X(ASSET_FONT, "Fuente")                                                                             \
  X(ASSET_DATA, "Datos")                                                                              \
  X(ASSET_OTHER, "Otro")                                                                              \
  X(ASSET_UNASSIGNED, "Sin asignar")                                                                  \
  X(ORIGIN_DECLARED, "declarado")                                                                     \
  X(ORIGIN_FOLDER, "carpeta")                                                                         \
  X(ORIGIN_DETECTED, "detectado")                                                                     \
  X(CONTENT_ALL_GAMES, "Todos los juegos")                                                            \
  X(CONTENT_SHARED, "Compartidos")                                                                    \
  X(CONTENT_ALL_TYPES, "Todos los tipos")                                                             \
  X(CONTENT_SEARCH, "Buscar por nombre")                                                              \
  X(CONTENT_IMPORT, "Importar...")                                                                    \
  X(CONTENT_IMPORTED, "Importado: %s")                                                                \
  X(CONTENT_IMPORT_HINT, "Copia un archivo a Content/. Con un juego en el filtro, va a su carpeta y queda declarado en él. Con el tipo «Música» en el filtro, el audio entra como música.") \
  X(CONTENT_COLUMN_ASSET, "Asset")                                                                    \
  X(CONTENT_COLUMN_TYPE, "Tipo")                                                                      \
  X(CONTENT_COLUMN_SIZE, "Tamaño")                                                                    \
  X(CONTENT_COLUMN_USES, "Juegos")                                                                    \
  X(CONTENT_PICK, "Elige un asset para verlo.")                                                       \
  X(CONTENT_FONT_SAMPLE, "Áé Ññ ¿Qué? 0123")                                                          \
  X(CONTENT_PLAY, "Reproducir")                                                                       \
  X(CONTENT_STOP, "Detener")                                                                          \
  X(CONTENT_ASSIGN, "Asignar a %s")                                                                   \
  X(CONTENT_ASSIGNED, "Declarado en %s.")                                                             \
  X(DETAILS_FILE, "Archivo")                                                                          \
  X(DETAILS_OPEN_FILE, "Abrir en el editor de código")                                                \
  X(DETAILS_SAVE, "Guardar en el descriptor")                                                         \
  X(DETAILS_SAVED, "Guardado en el descriptor.")                                                      \
  X(DETAILS_KEPT, "Otro programa cambió en el disco un campo que estás editando. Al guardar se escribe el tuyo; el resto del menú ya es el nuevo.") \
  X(DETAILS_RETRY, "El descriptor cambió o estaba ocupado mientras se guardaba; no se escribió nada. Tus cambios siguen aquí: pulsa Guardar otra vez.") \
  X(DETAILS_ENABLE, "Capacidades pedidas")                                                            \
  X(DETAILS_DISABLE, "Desactivadas")                                                                  \
  X(DETAILS_PARTS, "Partes")                                                                          \
  X(DETAILS_ASSETS, "Assets declarados")                                                              \
  X(DETAILS_REMOVE, "Retirar de la raíz...")                                                          \
  X(REMOVE_GAME_TITLE, "Retirar un juego")                                                            \
  X(REMOVE_GAME_TEXT, "Estos archivos de «%s» van a Games/Projects/.ae-trash/; nada se borra y se puede restaurar desde el Explorador:") \
  X(REMOVE_GAME_KEEP, "Sus assets se quedan en Content/: otro juego puede usarlos.")                   \
  X(REMOVE_GAME_CONFIRM, "Retirar")                                                                   \
  X(REMOVE_GAME_DONE, "«%s» se retiró; está en Juegos retirados del Explorador.")                       \
  X(PREFERENCES_CODE_EDITOR, "Editor de código")                                                      \
  X(PREFERENCES_CODE_EDITOR_HELP, "Vacío: la aplicación asociada al archivo. Ejemplo: code -g \"{file}:{line}\"") \
  /* Vista de juego y barra de reproducción (4C.7) */                                                 \
  X(PANEL_GAME, "Vista de juego")                                                                     \
  X(GAME_NOT_STARTED, "El juego de esta raíz no arrancó: la Consola dice por qué.")                   \
  X(PLAY_PLAY, "Jugar")                                                                               \
  X(PLAY_PAUSE, "Pausa")                                                                              \
  X(PLAY_STEP, "Paso")                                                                                \
  X(PLAY_STOP, "Detener")                                                                             \
  X(PLAY_STATE_PLAYING, "Jugando")                                                                    \
  X(PLAY_STATE_PAUSED, "En pausa")                                                                    \
  X(PLAY_STATE_STOPPED, "Detenido")                                                                   \
  X(PLAY_GAME, "Juego")                                                                               \
  X(PLAY_MENU, "Menú")                                                                                \
  X(PLAY_MAXIMIZE, "Maximizar la vista")                                                              \
  X(PLAY_RESTORE, "Restaurar la vista")                                                               \
  X(PLAY_BUILD_RUNNING, "Compilando...")                                                              \
  X(PLAY_BUILD_FAILED, "La compilación falló: el panel Compilación dice dónde")                       \
  X(PLAY_FOCUS_GAME, "El juego tiene el teclado · Mayús+F1 lo devuelve")                              \
  X(PLAY_FOCUS_EDITOR, "Un clic en la vista da el teclado al juego")                                  \
  X(PREFERENCES_PAUSE_GAME, "Pausar el juego sin foco de juego")                                      \
  X(PREFERENCES_PAUSE_GAME_HELP, "Sin marcar, la escena sigue avanzando con la entrada en neutro mientras se trabaja en los paneles. Si Windows le quita el foco al editor, el juego se pausa siempre.") \
  /* Editores de raíz desde el gestor y «Compilar y reabrir» (4C.7) */                                \
  X(LAUNCH_BUILDING, "Preparando el editor de «%s»...")                                               \
  X(LAUNCH_REOPENING, "Compilando y reabriendo el editor de «%s»...")                                 \
  X(LAUNCH_OPENED, "El editor de «%s» está abierto en su propia ventana.")                            \
  X(LAUNCH_CANCELLED, "Se canceló la preparación del editor de «%s».")                                \
  X(LAUNCH_NOT_STARTED, "El editor de «%s» no se pudo preparar: %s")                                  \
  X(LAUNCH_BUILD_FAILED, "La compilación del editor de «%s» falló (código %d).")                      \
  X(LAUNCH_NO_EXECUTABLE, "La compilación terminó, pero el editor de «%s» no está en Build/Editor.")  \
  X(LAUNCH_CANNOT_START, "El sistema no pudo abrir el editor de «%s».")                               \
  X(LAUNCH_OUTPUT, "Salida de la compilación")                                                        \
  X(BUILD_REOPEN_NEEDS_MANAGER, "Solo si este editor se abrió desde el gestor de proyectos y el gestor sigue abierto.") \
  /* Paneles de los sistemas del motor (4C.8) */                                                    \
  X(ANSWER_YES, "sí")                                                                                 \
  X(ANSWER_NO, "no")                                                                                  \
  X(PANEL_TIME, "Tiempo")                                                                             \
  X(TIME_STATE, "Reproducción")                                                                       \
  X(TIME_CLOCK, "Reloj de juego")                                                                     \
  X(TIME_CLOCK_RUNNING, "en marcha")                                                                  \
  X(TIME_CLOCK_STOPPED, "parado")                                                                     \
  X(TIME_DELTA, "Delta del último frame")                                                             \
  X(TIME_REAL, "Tiempo real")                                                                         \
  X(TIME_GAME, "Tiempo de juego")                                                                     \
  X(TIME_HELP, "El reloj de juego se para con la pausa del juego, con Pausa en la barra y sin el foco del sistema; el real nunca.") \
  X(PANEL_INPUT, "Entrada")                                                                           \
  X(INPUT_NEUTRAL, "Entrada en neutro")                                                               \
  X(INPUT_NEUTRAL_HELP, "Sin foco de juego o con la pausa del juego abierta, la escena ve todo suelto.") \
  X(INPUT_GAME_FOCUS, "Foco de juego")                                                                \
  X(INPUT_ACTIONS, "Acciones enlazadas")                                                              \
  X(INPUT_NO_BINDINGS, "La escena no enlazó ninguna acción.")                                         \
  X(INPUT_COLUMN_ACTION, "Acción")                                                                    \
  X(INPUT_COLUMN_CONTROLS, "Controles")                                                               \
  X(INPUT_COLUMN_LEVEL, "Nivel")                                                                      \
  X(INPUT_COLUMN_EDGES, "Flancos")                                                                    \
  X(INPUT_ACTION, "Acción %d")                                                                        \
  X(INPUT_DOWN, "pulsada")                                                                            \
  X(INPUT_UP, "suelta")                                                                               \
  X(INPUT_PRESSED_AGO, "pulsó hace %s s")                                                             \
  X(INPUT_RELEASED_AGO, "soltó hace %s s")                                                            \
  X(INPUT_PADS, "Mandos")                                                                             \
  X(INPUT_NO_PADS, "Ningún mando conectado.")                                                         \
  X(INPUT_PAD, "Mando %u: %s (%u botones)")                                                           \
  X(INPUT_MOUSE_TITLE, "Ratón")                                                                       \
  X(INPUT_CAPTURE_REQUESTED, "La escena pide encerrar el ratón")                                      \
  X(INPUT_CAPTURE_APPLIED, "El motor lo encierra ahora (con foco de juego)")                          \
  X(INPUT_CURSOR_VISIBLE, "Cursor de la escena visible")                                              \
  X(BINDING_KEYBOARD, "Teclado")                                                                      \
  X(BINDING_MOUSE, "Ratón")                                                                           \
  X(BINDING_GAMEPAD, "Mando %d")                                                                      \
  X(BINDING_AXIS, "eje %s%s (umbral %.2f)")                                                           \
  X(KEY_CODE, "tecla %d")                                                                             \
  X(MOUSE_LEFT, "izquierdo")                                                                          \
  X(MOUSE_RIGHT, "derecho")                                                                           \
  X(MOUSE_MIDDLE, "central")                                                                          \
  X(PAD_WEST, "Oeste")                                                                                \
  X(PAD_SOUTH, "Sur")                                                                                 \
  X(PAD_EAST, "Este")                                                                                 \
  X(PAD_NORTH, "Norte")                                                                               \
  X(PANEL_AUDIO, "Audio")                                                                             \
  X(AUDIO_GLOBAL, "Volumen global")                                                                   \
  X(AUDIO_MUSIC, "Música")                                                                            \
  X(AUDIO_EFFECTS, "Efectos")                                                                         \
  X(AUDIO_SOURCES, "Grupos: %d · fuentes: %d · sonando: %d · en pausa: %d")                            \
  X(AUDIO_HELP, "Los cambios se aplican al momento por la API del motor y duran hasta cerrar el editor. El volumen con el que arranca el juego está en Ajustes del proyecto.") \
  X(PANEL_ANIMATION, "Animación")                                                                     \
  X(ANIMATION_COUNT, "Animadores activos: %d")                                                        \
  X(ANIMATION_NONE, "Ningún animador activo.")                                                        \
  X(ANIMATION_COLUMN_ID, "Id")                                                                        \
  X(ANIMATION_COLUMN_GROUP, "Grupo")                                                                  \
  X(ANIMATION_COLUMN_CLIP, "Clip")                                                                    \
  X(ANIMATION_COLUMN_FRAME, "Cuadro")                                                                 \
  X(ANIMATION_COLUMN_SPEED, "Velocidad")                                                              \
  X(ANIMATION_COLUMN_STATE, "Estado")                                                                 \
  X(ANIMATION_CLIP, "cuadros %d a %d, %s por segundo")                                                \
  X(ANIMATION_NO_CLIP, "sin clip")                                                                    \
  X(ANIMATION_PLAYING, "avanza")                                                                      \
  X(ANIMATION_PAUSED, "en pausa")                                                                     \
  X(ANIMATION_FINISHED, "terminada")                                                                  \
  X(ANIMATION_GROUP_PAUSED, "grupo en pausa")                                                         \
  X(PANEL_PARTICLES, "Partículas")                                                                    \
  X(PARTICLES_COUNT, "%d de %d")                                                                      \
  X(PARTICLES_HELP, "Las vivas frente al cupo del motor: con el cupo lleno, las nuevas no se crean.") \
  X(PANEL_SAVE, "Guardado")                                                                           \
  X(SAVE_FILE, "Content/Save.json de la carpeta de este editor")                                      \
  X(SAVE_STATUS_OK, "Se leyó bien.")                                                                  \
  X(SAVE_STATUS_MISSING, "Todavía no existe: se crea al escribir la primera clave.")                  \
  X(SAVE_STATUS_BLOCKED, "No se pudo leer y el motor no lo sobrescribe; aquí tampoco se puede cambiar: %s") \
  X(SAVE_PENDING, "El juego tiene cambios sin escribir: se escriben al cerrar o al confirmar un cambio aquí.") \
  X(SAVE_KEYS, "Claves")                                                                              \
  X(SAVE_NO_KEYS, "Save.json no tiene claves.")                                                       \
  X(SAVE_COLUMN_KEY, "Clave")                                                                         \
  X(SAVE_COLUMN_VALUE, "Valor")                                                                       \
  X(SAVE_EDIT, "Editar")                                                                              \
  X(SAVE_DELETE, "Borrar")                                                                            \
  X(SAVE_APPLY, "Guardar...")                                                                         \
  X(SAVE_NEW_KEY, "Clave nueva")                                                                      \
  X(SAVE_VALUE_HINT, "Valor en JSON: 42, \"texto\", true")                                            \
  X(SAVE_ADD, "Añadir...")                                                                            \
  X(SAVE_NOT_JSON, "El valor no es JSON: %s")                                                         \
  X(SAVE_CONFIRM_TITLE, "Cambiar Save.json")                                                          \
  X(SAVE_CONFIRM_SET, "Se escribirá «%s» = %s en Save.json, ahora mismo.")                            \
  X(SAVE_CONFIRM_ERASE, "Se borrará «%s» de Save.json, ahora mismo.")                                 \
  X(SAVE_CONFIRM, "Escribir")                                                                         \
  X(SAVE_DONE, "Save.json se escribió.")                                                              \
  X(SAVE_FAILED, "Save.json no se escribió: %s")                                                      \
  X(SAVE_SLOTS, "Slots")                                                                              \
  X(SAVE_NO_SLOTS, "No hay slots en Content/Slots.")                                                  \
  X(SAVE_SLOT_VERSION, "Versión %d")                                                                  \
  X(SAVE_SLOT_ERROR, "No se pudo leer: %s")                                                           \
  X(PANEL_PERFORMANCE, "Rendimiento")                                                                 \
  X(PERFORMANCE_FRAME, "Frame del editor")                                                            \
  X(PERFORMANCE_GAME, "Coste del juego")                                                              \
  X(PERFORMANCE_LAST, "Último")                                                                       \
  X(PERFORMANCE_MAX, "Máximo")                                                                        \
  X(PERFORMANCE_MEAN, "Media")                                                                        \
  X(PERFORMANCE_SAMPLES, "%d frames medidos")                                                         \
  X(PERFORMANCE_RESET, "Reiniciar")                                                                   \
  X(PERFORMANCE_HELP, "Desde que se abrió el editor o desde Reiniciar. El frame del editor incluye la espera a la pantalla; el coste del juego es lo que tardan su Update y su Compose en la CPU.") \
  X(PANEL_RESOURCES, "Recursos")                                                                      \
  X(RESOURCES_LOADED, "Cargados por el juego")                                                        \
  X(RESOURCES_TEXTURES, "Texturas (%d)")                                                              \
  X(RESOURCES_SOUNDS, "Sonidos (%d)")                                                                 \
  X(RESOURCES_FONTS, "Fuentes (%d)")                                                                  \
  X(RESOURCES_MUSIC_NOTE, "Las músicas no se guardan en la caché: se abren cada vez que suenan.")    \
  X(RESOURCES_FAILED, "Cargas fallidas (%d)")                                                         \
  X(RESOURCES_NO_FAILURES, "Ninguna desde que se abrió el editor.")                                   \
  X(RESOURCES_FAILURE, "%s: %s (%d veces)")                                                           \
  X(RESOURCES_KIND_TEXTURE, "Textura")                                                                \
  X(RESOURCES_KIND_SOUND, "Sonido")                                                                   \
  X(RESOURCES_KIND_FONT, "Fuente")                                                                    \
  X(RESOURCES_KIND_MUSIC, "Música")                                                                   \
  X(PLAY_VIEW, "Vista")                                                                               \
  X(VIEW_EFFECTS, "Efectos (bloom y monitor)")                                                        \
  X(VIEW_SMOOTH, "Filtro suave")                                                                      \
  X(VIEW_INTEGER, "Escala entera")                                                                    \
  X(VIEW_POLICY_HELP, "La política de render de la escena: vuelve a la suya al cambiar de escena.")   \
  X(VIEW_SCREENSHOT, "Capturar la imagen (F12)")                                                      \
  X(VIEW_DIAGNOSTIC, "Copiar diagnóstico")                                                            \
  /* Ajustes del proyecto (4C.8) */                                                                   \
  X(SETTINGS_WINDOW_TITLE, "Título de la ventana")                                                    \
  X(SETTINGS_WINDOW_SIZE, "Tamaño de diseño")                                                         \
  X(SETTINGS_FRAME_LIMIT, "Límite de frames (0: sin límite)")                                         \
  X(SETTINGS_SFML_LOGS, "Silenciar los mensajes de SFML")                                             \
  X(SETTINGS_MAX_DELTA, "Delta máximo (s)")                                                           \
  X(SETTINGS_VOLUME, "Volumen global")                                                                \
  X(SETTINGS_BACKGROUND, "Fondo")                                                                     \
  X(SETTINGS_CURSOR_SIZE, "Tamaño del cursor")                                                        \
  X(SETTINGS_CURSOR_SPEED, "Velocidad del cursor con el mando")                                       \
  X(SETTINGS_DEADZONE, "Zona muerta del mando")                                                       \
  X(SETTINGS_ISSUES, "Problemas: el motor usaría el valor por defecto")                               \
  X(SETTINGS_SAVE, "Guardar")                                                                         \
  X(SETTINGS_RELOAD, "Volver a leer")                                                                 \
  X(SETTINGS_OPEN_FILE, "Abrir en el editor de código")                                               \
  X(SETTINGS_SAVED, "Content/Config.json se guardó.")                                                 \
  X(SETTINGS_FIX_TO_SAVE, "Corrige los problemas en rojo para guardar; los amarillos ya estaban en el archivo.") \
  X(SETTINGS_CHANGED_OUTSIDE, "Content/Config.json cambió fuera del editor desde que se leyó, y no se pisa. «Volver a leer» trae el del disco; tus cambios de aquí se pierden.") \
  X(SETTINGS_CANNOT_READ, "No se puede editar aquí: %s")                                              \
  X(SETTINGS_HELP, "Se aplica cuando el juego vuelve a arrancar: «Compilar y reabrir» lo lleva a la vista de juego y «Jugar en ventana aparte», a su ventana.") \
  X(SETTINGS_RUNNING, "Lo que leyó el motor al arrancar este editor")                                 \
  X(SETTINGS_RUNNING_OK, "Sin problemas.")                                                            \
  /* Catálogo */                                                                                      \
  X(PANEL_CATALOG, "Catálogo")                                                                        \
  X(CATALOG_HEADER, "Catálogo v%d: %s")                                                               \
  X(CATALOG_PROFILES, "Perfiles")                                                                     \
  X(CATALOG_MODULES, "Capacidades")                                                                   \
  X(CATALOG_AVAILABLE, "Disponible")                                                                  \
  X(CATALOG_PLANNED, "Fase %s")                                                                       \
  X(CATALOG_REQUIRED, "Obligatorias: %s")                                                             \
  X(CATALOG_DEFAULTS, "Por defecto: %s")                                                              \
  X(CATALOG_OPTIONAL, "Opcionales: %s")                                                               \
  X(CATALOG_REQUIRES, "Requiere: %s")                                                                 \
  X(CATALOG_EXAMPLE, "Ejemplo: %s")                                                                   \
  X(CATALOG_TEST, "Prueba de aceptación: %s")                                                         \
  X(CATALOG_NONE, "ninguna")                                                                          \
  /* Editor de niveles */                                                                             \
  X(WORKSPACE_LEVELS, "Niveles")                                                                      \
  X(PANEL_LEVELS, "Niveles")                                                                          \
  X(PANEL_HIERARCHY, "Jerarquía")                                                                     \
  X(PANEL_INSPECTOR, "Inspector")                                                                     \
  X(PANEL_LEVEL_VIEW, "Vista del nivel")                                                              \
  X(LEVELS_NO_PROJECTS, "Esta raíz no tiene juegos con niveles: se crean con el perfil level-2d.")    \
  X(LEVELS_GAME, "Juego")                                                                             \
  X(LEVELS_EMPTY, "Este juego todavía no tiene niveles.")                                             \
  X(LEVELS_NEW, "Nuevo...")                                                                           \
  X(LEVELS_DUPLICATE, "Duplicar...")                                                                  \
  X(LEVELS_RENAME, "Renombrar...")                                                                    \
  X(LEVELS_DELETE, "Eliminar...")                                                                     \
  X(LEVELS_OPEN, "Abrir")                                                                             \
  X(LEVELS_OPEN_MARK, "%s  (abierto)")                                                                \
  X(LEVELS_DIRTY_MARK, "%s  (abierto, sin guardar)")                                                  \
  X(LEVELS_SAVE, "Guardar")                                                                           \
  X(LEVELS_RELOAD, "Recargar")                                                                        \
  X(LEVELS_CURRENT, "Nivel abierto: %s")                                                              \
  X(LEVELS_UNSAVED, "Cambios sin guardar")                                                            \
  X(LEVELS_ALL_SAVED, "Todo guardado")                                                                \
  X(LEVELS_CHANGED_OUTSIDE, "El archivo cambió fuera del editor: guardar no lo pisará.")              \
  X(LEVELS_OVERWRITE, "Sobrescribir")                                                                 \
  X(LEVELS_PROBLEMS, "Problemas (%d)")                                                                \
  X(LEVELS_NO_LEVEL, "Abre o crea un nivel en el panel Niveles.")                                     \
  X(LEVELS_NAME_HINT, "Una letra y luego letras, dígitos, _ o -")                                     \
  X(LEVELS_NEW_TITLE, "Nuevo nivel")                                                                  \
  X(LEVELS_DUPLICATE_TITLE, "Duplicar «%s» como")                                                     \
  X(LEVELS_RENAME_TITLE, "Renombrar «%s» como")                                                       \
  X(LEVELS_DELETE_TEXT, "«%s» va a Content/Scenes/%s/.ae-trash/: nada se borra y se puede recuperar.") \
  X(LEVELS_ACCEPT, "Aceptar")                                                                         \
  X(LEVELS_CANCEL, "Cancelar")                                                                        \
  X(LEVELS_ASK_TITLE, "Cambios sin guardar")                                                          \
  X(LEVELS_ASK_TEXT, "El nivel «%s» tiene cambios sin guardar.")                                      \
  X(LEVELS_ASK_SAVE, "Guardar")                                                                       \
  X(LEVELS_ASK_DISCARD, "Descartar")                                                                  \
  X(LEVELS_CONFLICT_TITLE, "El archivo cambió fuera")                                                 \
  X(LEVELS_CONFLICT_TEXT, "«%s» cambió fuera del editor desde que se abrió y no se escribió nada. Recargar descarta tus cambios; sobrescribir descarta los de fuera.") \
  X(LEVELS_STATUS_SAVED, "«%s» guardado.")                                                            \
  X(LEVELS_STATUS_UNCHANGED, "«%s» no tenía cambios.")                                                \
  X(LEVELS_STATUS_OPENED, "«%s» abierto.")                                                            \
  X(LEVELS_STATUS_CREATED, "«%s» creado.")                                                            \
  X(LEVELS_STATUS_TRASHED, "«%s» quedó en la papelera del juego.")                                    \
  X(LEVELS_STATUS_RENAMED, "«%s» ahora se llama «%s».")                                               \
  X(LEVELS_STATUS_DUPLICATED, "«%s» duplicado como «%s».")                                            \
  X(LEVELS_STATUS_RELOADED, "«%s» recargado del disco.")                                              \
  X(LEVELS_STATUS_FAILED, "No se pudo: %s")                                                           \
  X(LEVELS_STATUS_REFUSED, "No se aplicó: %s")                                                        \
  X(LEVELS_STATUS_OUTSIDE, "«%s» cambió fuera del editor: no se escribió nada.")                      \
  X(LEVELS_STATUS_PLAYING, "Jugando una copia de «%s»: lo que pase al jugar no cambia el nivel.")     \
  X(LEVELS_STATUS_STOPPED, "Partida detenida: el nivel sigue como estaba.")                           \
  X(LEVELS_PLAY, "Jugar")                                                                             \
  X(LEVELS_STOP, "Detener")                                                                           \
  X(LEVELS_PLAY_NO_GAME, "El juego de esta raíz no arrancó: la Consola dice por qué.")                \
  X(LEVELS_PLAY_NO_LEVEL, "Abre un nivel para jugarlo.")                                              \
  X(LEVELS_PLAY_NOT_BUILT, "Este editor no tiene «%s» compilado: usa Compilar y reabrir.")            \
  X(LEVELS_GAME_ELSEWHERE, "La partida se ve en la Vista de juego.")                                  \
  X(HIERARCHY_CREATE, "Crear")                                                                        \
  X(HIERARCHY_CREATE_CHILD, "Crear hijo")                                                             \
  X(HIERARCHY_DUPLICATE, "Duplicar")                                                                  \
  X(HIERARCHY_DELETE, "Eliminar")                                                                     \
  X(HIERARCHY_UP, "Subir")                                                                            \
  X(HIERARCHY_DOWN, "Bajar")                                                                          \
  X(HIERARCHY_RENAME, "Renombrar")                                                                    \
  X(HIERARCHY_COPY, "Copiar")                                                                         \
  X(HIERARCHY_PASTE, "Pegar")                                                                         \
  X(HIERARCHY_PASTE_INSIDE, "Pegar dentro")                                                           \
  X(HIERARCHY_UNPARENT, "Sacar de su padre")                                                          \
  X(HIERARCHY_NEW_NAME, "Objeto %d")                                                                  \
  X(HIERARCHY_DROP_ROOT, "Suelta aquí para dejarlo sin padre")                                        \
  X(INSPECTOR_NONE, "Elige un objeto en la Jerarquía o en la vista del nivel.")                       \
  X(INSPECTOR_MANY, "%d objetos elegidos: se muestra el último.")                                     \
  X(INSPECTOR_ID, "ID %d")                                                                            \
  X(INSPECTOR_NAME, "Nombre")                                                                         \
  X(INSPECTOR_PARENT, "Padre: %s")                                                                    \
  X(INSPECTOR_NO_PARENT, "(ninguno)")                                                                 \
  X(INSPECTOR_LAYER, "Capa")                                                                          \
  X(INSPECTOR_ORDER, "Orden")                                                                         \
  X(INSPECTOR_POSITION, "Posición")                                                                   \
  X(INSPECTOR_ROTATION, "Giro")                                                                       \
  X(INSPECTOR_SCALE, "Escala")                                                                        \
  X(INSPECTOR_ADD, "Añadir componente")                                                               \
  X(INSPECTOR_REMOVE, "Quitar")                                                                       \
  X(COMPONENT_SPRITE, "Imagen")                                                                       \
  X(COMPONENT_ANIMATION, "Animación")                                                                 \
  X(COMPONENT_COLLIDER, "Colisión")                                                                   \
  X(COMPONENT_AUDIO, "Sonido")                                                                        \
  X(COMPONENT_CAMERA, "Cámara")                                                                       \
  X(COMPONENT_MARKER, "Marcador")                                                                     \
  X(COMPONENT_BEHAVIOR, "Comportamiento")                                                             \
  X(FIELD_TEXTURE, "Textura")                                                                         \
  X(FIELD_RECT, "Recorte")                                                                            \
  X(FIELD_ORIGIN, "Origen")                                                                           \
  X(FIELD_CENTER_ORIGIN, "Centrar")                                                                   \
  X(FIELD_COLOR, "Color")                                                                             \
  X(FIELD_VISIBLE, "Visible")                                                                         \
  X(FIELD_FIRST, "Primer cuadro")                                                                     \
  X(FIELD_FRAMES, "Cuadros")                                                                          \
  X(FIELD_FPS, "Cuadros por segundo")                                                                 \
  X(FIELD_COLUMNS, "Columnas")                                                                        \
  X(FIELD_FRAME_SIZE, "Tamaño del cuadro")                                                            \
  X(FIELD_LOOP, "En bucle")                                                                           \
  X(FIELD_AUTOPLAY, "Arranca sola")                                                                   \
  X(FIELD_BOX, "Caja")                                                                                \
  X(FIELD_TRIGGER, "Disparador")                                                                      \
  X(FIELD_SOUND, "Archivo")                                                                           \
  X(FIELD_MUSIC, "Es música")                                                                         \
  X(FIELD_VOLUME, "Volumen")                                                                          \
  X(FIELD_SIZE, "Tamaño")                                                                             \
  X(FIELD_PRIMARY, "Primaria")                                                                        \
  X(FIELD_KIND, "Tipo")                                                                               \
  X(FIELD_HAS_BOX, "Con caja")                                                                        \
  X(FIELD_UNDECLARED, "%s: el juego no declara este parámetro")                                       \
  X(FIELD_UNKNOWN_BEHAVIOR, "El juego que corre en el editor no registra «%s».")                      \
  X(FIELD_NO_GAME_BEHAVIORS, "Sin el juego en marcha no se conocen sus comportamientos.")             \
  X(VIEW_SELECT, "Elegir")                                                                            \
  X(VIEW_MOVE, "Mover")                                                                               \
  X(VIEW_ROTATE, "Girar")                                                                             \
  X(VIEW_SCALE, "Escalar")                                                                            \
  X(VIEW_GRID, "Rejilla")                                                                             \
  X(VIEW_SNAP, "Ajustar")                                                                             \
  X(VIEW_FRAME, "Encuadrar")                                                                          \
  X(VIEW_UNDO, "Deshacer")                                                                            \
  X(VIEW_REDO, "Rehacer")                                                                             \
  X(VIEW_CAMERA, "Cámara")                                                                            \
  /* Capas, prefabs y ayudas del editor de niveles */                                                 \
  X(PANEL_LAYERS, "Capas")                                                                            \
  X(PANEL_PREFABS, "Prefabs")                                                                         \
  X(LAYERS_NEW, "Nueva")                                                                              \
  X(LAYERS_RENAME, "Renombrar")                                                                       \
  X(LAYERS_DELETE, "Eliminar")                                                                        \
  X(LAYERS_FORWARD, "Delante")                                                                        \
  X(LAYERS_BACKWARD, "Detrás")                                                                        \
  X(LAYERS_VISIBLE, "Visible")                                                                        \
  X(LAYERS_LOCKED, "Bloqueada")                                                                       \
  X(LAYERS_ACTIVE, "Los objetos nuevos nacen en la capa marcada. La de arriba se dibuja delante.")    \
  X(LAYERS_LOCKED_HINT, "Una capa bloqueada no se elige en la vista; en la jerarquía, sí.")           \
  X(LAYERS_HAS_OBJECTS, "Tiene objetos: muévelos a otra capa o elimínalos antes.")                    \
  X(LAYERS_LAST, "Un nivel conserva al menos una capa.")                                              \
  X(LAYERS_NEW_TITLE, "Nueva capa")                                                                   \
  X(LAYERS_RENAME_TITLE, "Renombrar la capa «%s»")                                                    \
  X(LAYERS_NAME, "Nombre")                                                                            \
  X(LAYERS_ACCEPT, "Aceptar")                                                                         \
  X(LAYERS_CANCEL, "Cancelar")                                                                        \
  X(LAYERS_NEW_NAME, "capa%d")                                                                        \
  X(LAYERS_OBJECTS, "%d objetos")                                                                     \
  X(PREFABS_SAVE, "Guardar lo elegido como prefab")                                                   \
  X(PREFABS_PLACE, "Colocar")                                                                         \
  X(PREFABS_DELETE, "Eliminar")                                                                       \
  X(PREFABS_EMPTY, "Este juego todavía no tiene prefabs: elige un objeto y guárdalo como prefab.")    \
  X(PREFABS_HINT, "Arrastra un prefab a la vista para colocarlo donde lo sueltes; Colocar lo pone en el centro.") \
  X(PREFABS_DIALOG_TITLE, "Guardar como prefab")                                                      \
  X(PREFABS_NAME, "Nombre")                                                                           \
  X(PREFABS_ACCEPT, "Guardar")                                                                        \
  X(PREFABS_CANCEL, "Cancelar")                                                                       \
  X(PREFABS_EXISTS_TEXT, "Ya hay un prefab «%s». ¿Sustituirlo? Lo que ya está colocado no cambia.")   \
  X(PREFABS_OVERWRITE, "Sustituir")                                                                   \
  X(PREFABS_DELETE_TEXT, "«%s» irá a la papelera de los prefabs. Lo que ya está colocado no cambia.") \
  X(PREFABS_STATUS_SAVED, "Prefab «%s» guardado.")                                                    \
  X(PREFABS_STATUS_EXISTS, "Ya hay un prefab «%s».")                                                  \
  X(PREFABS_STATUS_PLACED, "Prefab «%s» colocado.")                                                   \
  X(PREFABS_STATUS_TRASHED, "Prefab «%s» en la papelera.")                                            \
  X(HIERARCHY_SAVE_PREFAB, "Guardar como prefab")                                                     \
  X(LEVELS_IMAGE_NAME, "Imagen")                                                                      \
  X(LEVELS_STATUS_DROPPED, "Imagen %s colocada.")                                                     \
  X(VIEW_HELP, "Q W E R: herramientas · F: encuadrar · rueda: zoom · botón central o derecho: desplazar · Alt: ajuste al revés")

namespace AeEditor::Strings {
#define AE_EDITOR_STRING_CONSTANT(name, text) inline constexpr const char *name = text;
  AE_EDITOR_STRINGS(AE_EDITOR_STRING_CONSTANT)
#undef AE_EDITOR_STRING_CONSTANT

  // Todos los textos, para comprobar que las fuentes los cubren.
#define AE_EDITOR_STRING_ENTRY(name, text) text,
  inline constexpr const char *const ALL[] = {AE_EDITOR_STRINGS(AE_EDITOR_STRING_ENTRY)};
#undef AE_EDITOR_STRING_ENTRY
} // namespace AeEditor::Strings
