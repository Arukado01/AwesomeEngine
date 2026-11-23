#pragma once

// Textos de CharacterLab, en español y en UTF-8, como los del editor (Editor/Strings.h): traducir es cambiar esta tabla.
// Solo caracteres de Latin-1, los que cargan las fuentes del editor; la prueba characterlab.document lo comprueba.
#define AE_CHARACTERLAB_STRINGS(X)                                                                                \
  /* Paneles del espacio de trabajo «Personajes» */                                                               \
  X(PANEL_CHARACTERS, "Personajes")                                                                               \
  X(PANEL_CANVAS, "Lienzo")                                                                                       \
  X(PANEL_LAYERS, "Capas")                                                                                        \
  /* Personajes: proyecto, catálogo y dibujos */                                                                  \
  X(NO_ROOT, "Abre una raíz para dibujar las piezas de sus personajes.")                                          \
  X(PROJECT, "Proyecto")                                                                                          \
  X(PROJECT_NONE, "Elige un proyecto")                                                                            \
  X(NO_PROJECTS, "Ningún proyecto de esta raíz declara un catálogo de personajes (characterCatalog).")             \
  X(CATALOG_OK, "Catálogo %s: %d definiciones, %d piezas y %d rigs")                                              \
  X(CATALOG_FAILED, "El catálogo %s no se pudo abrir:")                                                           \
  X(DRAWINGS, "Dibujos")                                                                                          \
  X(NO_DRAWINGS, "Todavía no hay dibujos en este proyecto.")                                                      \
  X(NEW_DRAWING, "Nuevo dibujo...")                                                                               \
  X(DRAWING_NAME, "Nombre")                                                                                       \
  X(DRAWING_NAME_RULE, "Letras sin tilde, números, guion y guion bajo; hasta 48.")                                \
  X(DRAWING_WIDTH, "Ancho")                                                                                       \
  X(DRAWING_HEIGHT, "Alto")                                                                                       \
  X(CREATE, "Crear")                                                                                              \
  X(CANCEL, "Cancelar")                                                                                           \
  X(OPEN, "Abrir")                                                                                                \
  X(CLOSE_DRAWING, "Cerrar dibujo")                                                                               \
  X(DRAWING_OPEN, "Abierto: %s (%d × %d)")                                                                        \
  X(SAVED, "Guardado en la raíz.")                                                                                \
  X(UNSAVED, "Cambios sin guardar: se guardan solos en unos segundos.")                                           \
  /* Lienzo */                                                                                                    \
  X(NO_DRAWING, "Crea o abre un dibujo en el panel Personajes.")                                                  \
  X(UNDO, "Deshacer")                                                                                             \
  X(REDO, "Rehacer")                                                                                              \
  X(UNDO_STEP, "Deshacer: %s")                                                                                    \
  X(REDO_STEP, "Rehacer: %s")                                                                                     \
  X(ZOOM, "Zoom %d×")                                                                                             \
  /* Capas */                                                                                                     \
  X(LAYER_VISIBLE, "Visible")                                                                                     \
  X(LAYER_LOCKED, "Bloqueada")                                                                                    \
  X(LAYER_HIDDEN_MARK, "(oculta)")                                                                                \
  X(LAYER_LOCKED_MARK, "(bloqueada)")                                                                             \
  X(LAYER_OPACITY, "Opacidad")                                                                                    \
  X(LAYER_NAME, "Nombre de la capa")                                                                              \
  X(LAYER_NAME_RULE, "El nombre de una capa tiene de 1 a 64 bytes, sin caracteres de control.")                   \
  X(LAYER_ADD, "Nueva")                                                                                           \
  X(LAYER_DUPLICATE, "Duplicar")                                                                                  \
  X(LAYER_REMOVE, "Eliminar")                                                                                     \
  X(LAYER_UP, "Subir")                                                                                            \
  X(LAYER_DOWN, "Bajar")                                                                                          \
  X(LAYER_BACKGROUND, "Fondo")                                                                                    \
  X(LAYER_NEW, "Capa %d")                                                                                         \
  X(LAYER_COPY, "%s copia")                                                                                       \
  /* Pasos del historial */                                                                                       \
  X(STEP_ADD_LAYER, "Nueva capa")                                                                                 \
  X(STEP_DUPLICATE_LAYER, "Duplicar capa")                                                                        \
  X(STEP_REMOVE_LAYER, "Eliminar capa")                                                                           \
  X(STEP_MOVE_LAYER, "Mover capa")                                                                                \
  X(STEP_RENAME_LAYER, "Renombrar capa")                                                                          \
  X(STEP_SHOW_LAYER, "Mostrar u ocultar capa")                                                                    \
  X(STEP_LOCK_LAYER, "Bloquear o desbloquear capa")                                                               \
  X(STEP_LAYER_OPACITY, "Opacidad de capa")                                                                       \
  X(STEP_SYMMETRY, "Simetría")                                                                                    \
  X(STEP_PAINT, "Pintar")

namespace AeCharacterLab::Strings {
#define AE_CHARACTERLAB_STRING_CONSTANT(name, text) inline constexpr const char *name = text;
  AE_CHARACTERLAB_STRINGS(AE_CHARACTERLAB_STRING_CONSTANT)
#undef AE_CHARACTERLAB_STRING_CONSTANT

  // Todos los textos, en el orden de la tabla: la prueba comprueba que las fuentes del editor los cubren.
#define AE_CHARACTERLAB_STRING_ENTRY(name, text) text,
  inline constexpr const char *const ALL[] = {AE_CHARACTERLAB_STRINGS(AE_CHARACTERLAB_STRING_ENTRY)};
#undef AE_CHARACTERLAB_STRING_ENTRY
} // namespace AeCharacterLab::Strings
