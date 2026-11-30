#pragma once

// Textos de la interfaz del editor, en español y en UTF-8 (Docs 12, D-10). Un solo lugar: traducir es cambiar esta tabla.
// Solo caracteres de Latin-1: son los que cargan las dos fuentes del editor; la prueba editor.fonts lo comprueba.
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
  X(STATUS_ENGINE, "Motor %s")                                                                        \
  X(STATUS_FRAME, "%s ms")

namespace AeEditor::Strings {
#define AE_EDITOR_STRING_CONSTANT(name, text) inline constexpr const char *name = text;
  AE_EDITOR_STRINGS(AE_EDITOR_STRING_CONSTANT)
#undef AE_EDITOR_STRING_CONSTANT

  // Todos los textos, en el orden de la tabla: sirve para comprobar que las fuentes del editor los cubren.
#define AE_EDITOR_STRING_ENTRY(name, text) text,
  inline constexpr const char *const ALL[] = {AE_EDITOR_STRINGS(AE_EDITOR_STRING_ENTRY)};
#undef AE_EDITOR_STRING_ENTRY
} // namespace AeEditor::Strings
