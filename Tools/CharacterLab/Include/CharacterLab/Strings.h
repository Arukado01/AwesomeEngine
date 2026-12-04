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
  X(ZOOM_IN, "+")                                                                                                 \
  X(ZOOM_OUT, "-")                                                                                                \
  X(ZOOM_FIT, "Ajustar")                                                                                          \
  X(GRID, "Cuadrícula")                                                                                           \
  X(GRID8, "Rejilla de 8")                                                                                        \
  X(TOOL_PENCIL, "Lápiz")                                                                                         \
  X(TOOL_ERASER, "Borrador")                                                                                      \
  X(TOOL_FILL, "Relleno")                                                                                         \
  X(TOOL_LINE, "Línea")                                                                                           \
  X(TOOL_RECTANGLE, "Rectángulo")                                                                                 \
  X(TOOL_ELLIPSE, "Elipse")                                                                                       \
  X(TOOL_PICKER, "Cuentagotas")                                                                                   \
  X(TOOL_SELECT, "Selección")                                                                                     \
  X(TOOL_LASSO, "Lazo")                                                                                           \
  X(TOOL_MOVE, "Mover")                                                                                           \
  X(TOOL_HINT, "%s (tecla %s)")                                                                                   \
  X(BRUSH_LABEL, "Pincel")                                                                                        \
  X(BRUSH_SIZE, "%d px")                                                                                          \
  X(FILLED, "Llena")                                                                                              \
  X(MIRROR_HORIZONTAL, "Espejo horizontal")                                                                       \
  X(MIRROR_VERTICAL, "Espejo vertical")                                                                           \
  X(AXIS_X, "Eje X")                                                                                              \
  X(AXIS_Y, "Eje Y")                                                                                              \
  X(SELECTION_ALL, "Todo")                                                                                        \
  X(SELECTION_NONE, "Nada")                                                                                       \
  X(COPY, "Copiar")                                                                                               \
  X(CUT, "Cortar")                                                                                                \
  X(PASTE, "Pegar")                                                                                               \
  X(DUPLICATE, "Duplicar")                                                                                        \
  X(DELETE_SELECTION, "Borrar")                                                                                   \
  X(COMMIT, "Asentar")                                                                                            \
  X(TRANSFORM, "Transformar...")                                                                                  \
  X(ROTATE_RIGHT, "Girar 90° a la derecha")                                                                       \
  X(ROTATE_LEFT, "Girar 90° a la izquierda")                                                                      \
  X(ROTATE_HALF, "Girar 180°")                                                                                    \
  X(FLIP_HORIZONTAL, "Voltear en horizontal")                                                                     \
  X(FLIP_VERTICAL, "Voltear en vertical")                                                                         \
  X(SCALE_DOUBLE, "Escalar ×2")                                                                                   \
  X(SCALE_TRIPLE, "Escalar ×3")                                                                                   \
  X(SCALE_HALF, "Escalar ×½")                                                                                     \
  X(FLOATING_HINT, "Arrastra con Mover; Intro asienta y Esc cancela.")                                            \
  X(LOCKED_HINT, "La capa activa está bloqueada: no se pinta en ella.")                                           \
  X(EXPORT_DRAWING, "Exportar PNG")                                                                               \
  X(EXPORT_LAYER, "Exportar capa")                                                                                \
  X(EXPORTED, "Exportado en %s")                                                                                  \
  /* Colores y paletas */                                                                                         \
  X(PANEL_COLORS, "Colores")                                                                                      \
  X(COLOR_PRIMARY, "Principal")                                                                                   \
  X(COLOR_SECONDARY, "Secundario")                                                                                \
  X(COLOR_SWAP, "Intercambiar")                                                                                   \
  X(PALETTE, "Paleta")                                                                                            \
  X(PALETTE_NEW, "Nueva")                                                                                         \
  X(PALETTE_CLONE, "Clonar")                                                                                      \
  X(PALETTE_IMPORT, "Importar...")                                                                                \
  X(PALETTE_EXPORT, "Exportar")                                                                                   \
  X(PALETTE_ADD, "Añadir el principal")                                                                           \
  X(PALETTE_REMOVE, "Quitar el elegido")                                                                          \
  X(PALETTE_HINT, "Clic: color principal. Clic derecho: secundario.")                                             \
  X(PALETTE_UNSAVED, "Paleta de partida: se guarda en el proyecto al cambiarla.")                                 \
  X(PALETTE_NEW_NAME, "Paleta")                                                                                   \
  X(PICK_PNG, "Elige una imagen PNG")                                                                             \
  X(PICK_PALETTE, "Elige una paleta (.gpl, .hex o .json)")                                                        \
  X(NEW_FROM_PNG, "Nuevo desde PNG...")                                                                           \
  X(LAYER_IMPORT, "Importar PNG...")                                                                              \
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
  X(STEP_PAINT, "Pintar")                                                                                         \
  X(STEP_ERASE, "Borrar")                                                                                         \
  X(STEP_FILL, "Rellenar")                                                                                        \
  X(STEP_LINE, "Línea")                                                                                           \
  X(STEP_RECTANGLE, "Rectángulo")                                                                                 \
  X(STEP_ELLIPSE, "Elipse")                                                                                       \
  X(STEP_MOVE_SELECTION, "Mover selección")                                                                       \
  X(STEP_DELETE, "Borrar selección")                                                                              \
  X(STEP_TRANSFORM, "Transformar")                                                                                \
  X(STEP_PASTE, "Pegar")                                                                                          \
  X(STEP_DUPLICATE, "Duplicar selección")                                                                         \
  X(STEP_IMPORT_LAYER, "Importar capa")                                                                           \
  /* Mesa de importación (5B.3) */                                                                                \
  X(PANEL_IMPORT, "Importación")                                                                                  \
  X(SHEETS, "Hojas")                                                                                              \
  X(NO_SHEETS, "Todavía no hay hojas en este proyecto.")                                                          \
  X(SHEET_IMPORT, "Importar hoja...")                                                                             \
  X(SHEET_CLOSE, "Cerrar hoja")                                                                                   \
  X(PICK_SHEET, "Elige una imagen o una hoja de sprites PNG")                                                     \
  X(SHEET_OPEN, "Abierta: %s (%d × %d, %d celdas)")                                                               \
  X(SHEET_NONE, "Importa o abre una hoja para cortarla y prepararla como pieza.")                                \
  X(CUT_SECTION, "Cortar")                                                                                        \
  X(CUT_WHOLE, "Imagen entera")                                                                                   \
  X(CUT_GRID, "Cuadrícula")                                                                                       \
  X(CUT_MANUAL, "A mano")                                                                                         \
  X(CUT_ALPHA, "Por transparencia")                                                                               \
  X(CUT_WHOLE_APPLY, "Usar la imagen entera")                                                                     \
  X(CUT_GRID_APPLY, "Cortar en cuadrícula")                                                                       \
  X(CUT_ALPHA_APPLY, "Detectar regiones")                                                                         \
  X(CUT_MANUAL_HINT, "Arrastra con el botón derecho en la hoja para añadir un rectángulo.")                       \
  X(GRID_ORIGIN, "Origen")                                                                                        \
  X(GRID_CELL, "Celda")                                                                                           \
  X(GRID_SPACING, "Separación")                                                                                   \
  X(GRID_COUNT, "Columnas y filas")                                                                               \
  X(GRID_FIT, "Ajustar a la imagen")                                                                              \
  X(GRID_SUMMARY, "%d celdas enteras; %d incompletas se quedan fuera.")                                           \
  X(CELLS_SELECTED, "%d de %d celdas elegidas")                                                                   \
  X(CELLS_ALL, "Todas")                                                                                           \
  X(CELLS_NONE, "Ninguna")                                                                                        \
  X(CELLS_HINT, "Clic: elegir; Ctrl: añadir o quitar; Mayús: rango; arrastrar: rectángulo de selección.")        \
  X(CELL_MERGE, "Unir")                                                                                           \
  X(CELL_SPLIT, "Dividir")                                                                                        \
  X(CELL_SPLIT_VERTICAL, "Corte vertical")                                                                        \
  X(CELL_SPLIT_AT, "En el píxel")                                                                                 \
  X(CELL_DISCARD, "Descartar")                                                                                    \
  X(CELL_KEEP, "Recuperar")                                                                                       \
  X(CELL_BLANK, "Vacía a propósito")                                                                              \
  X(CELL_FILLED, "Con arte")                                                                                      \
  X(CELL_REMOVE, "Quitar")                                                                                        \
  X(CELL_DISCARD_EMPTY, "Descartar las vacías")                                                                   \
  X(CELLS_DISCARDED, "Descartadas %d celdas sin ningún píxel visible.")                                          \
  X(PIVOT_SECTION, "Pivote y recorte")                                                                            \
  X(PIVOT_SHEET, "Pivote de la hoja")                                                                             \
  X(PIVOT_OWN, "Pivote propio")                                                                                   \
  X(PIVOT_APPLY, "Aplicar a las elegidas")                                                                        \
  X(PIVOT_RESET, "Volver al de la hoja")                                                                          \
  X(PIVOT_HINT, "Pivote en la celda, desde su esquina. Alt+clic en la hoja lo pone en ese píxel en las elegidas.") \
  X(PIVOT_ASTRAY_ONE, "El pivote de la celda %d cae fuera de ella: el arte se dibujará lejos de los pies. Corrígelo en Pivote y recorte.") \
  X(PIVOT_ASTRAY, "El pivote de %d celdas cae fuera de ellas: el arte se dibujará lejos de los pies. Corrígelo en Pivote y recorte.") \
  X(TRIM, "Recortar la transparencia (el pivote no se mueve de su píxel)")                                        \
  X(PART_SECTION, "Pieza")                                                                                        \
  X(PART_ID, "ID de la pieza")                                                                                    \
  X(PART_SLOT, "Slot")                                                                                            \
  X(PART_FAMILY, "Familia")                                                                                       \
  X(PART_RIG, "Rig")                                                                                              \
  X(PART_VARIANTS, "Variantes")                                                                                   \
  X(PART_CHANNELS, "Canales")                                                                                     \
  X(PART_MIRROR, "Admite espejo")                                                                                 \
  X(PART_LIST_HINT, "Variantes y canales, separados por comas. Las variantes de las celdas se añaden solas.")    \
  X(FRAGMENTS, "Fragmentos")                                                                                      \
  X(FRAGMENT_ADD, "Añadir fragmento")                                                                             \
  X(FRAGMENT_REMOVE, "Quitar")                                                                                    \
  X(FRAGMENT_ID, "ID")                                                                                            \
  X(FRAGMENT_LAYER, "Capa")                                                                                       \
  X(FRAGMENT_SOCKET, "Socket")                                                                                    \
  X(FRAGMENT_TITLE, "Fragmento %zu")                                                                              \
  X(FRAGMENT_NO_CHANNEL, "Sin canal")                                                                             \
  X(FRAGMENT_CHANNEL_HINT, "Canal tintable del fragmento: uno de los Canales de la pieza. Sin canal, el fragmento no se tiñe.") \
  X(FRAGMENT_CHANNEL, "Canal")                                                                                    \
  X(NO_VALUE, "(ninguno)")                                                                                        \
  X(FIRST_FRAGMENT, "(el primero)")                                                                               \
  X(VARIOUS, "(varios)")                                                                                          \
  X(LABELS_SECTION, "Etiquetas")                                                                                  \
  X(LABEL_FRAGMENT, "Fragmento")                                                                                  \
  X(LABEL_VARIANT, "Variante")                                                                                    \
  X(LABEL_ACTION, "Acción")                                                                                       \
  X(LABEL_VIEW, "Vista")                                                                                          \
  X(LABEL_NUMBER, "Numerar desde")                                                                                \
  X(LABEL_CLEAR, "Borrar etiquetas")                                                                              \
  X(LABEL_SET, "Poner")                                                                                           \
  X(LABEL_HINT, "Se ponen en las elegidas. Sin cuadro, al validar se numeran solas en orden de lectura.")        \
  X(LABEL_PICK, "Elige celdas en la hoja: clic, Ctrl+clic, Mayús+clic o arrastrar.")                              \
  X(CELL_INFO, "Celda %d: %d, %d, %d × %d; %s")                                                                   \
  X(CELL_UNLABELED, "sin etiquetar")                                                                              \
  X(CELL_OUT, "descartada")                                                                                       \
  X(LAYOUT_SECTION, "Distribución")                                                                               \
  X(LAYOUT_HINT, "Hoja con contrato: columna = f0 + n0 · (f1 + n1 · ...), del campo que cambia más deprisa al más lento.") \
  X(LAYOUT_COLUMNS, "Columnas")                                                                                   \
  X(LAYOUT_ROWS, "Filas")                                                                                         \
  X(LAYOUT_ADD, "Añadir campo")                                                                                   \
  X(LAYOUT_APPLY, "Aplicar la distribución")                                                                      \
  X(FIELD_NAME, "Nombre")                                                                                         \
  X(FIELD_COUNT, "Valores")                                                                                       \
  X(FIELD_ROLE, "Papel")                                                                                          \
  X(FIELD_VALUES, "Nombres, separados por comas")                                                                 \
  X(FIELD_PICK, "Valor que se conserva")                                                                          \
  X(ROLE_FRAME, "Cuadro")                                                                                         \
  X(ROLE_ACTION, "Acción")                                                                                        \
  X(ROLE_VIEW, "Vista")                                                                                           \
  X(ROLE_VARIANT, "Variante")                                                                                     \
  X(ROLE_FRAGMENT, "Fragmento")                                                                                   \
  X(ROLE_PICK, "Elegir uno")                                                                                      \
  X(ROLE_IGNORE, "Ignorar")                                                                                       \
  X(VALIDATE, "Validar y previsualizar")                                                                          \
  X(VALID, "Válida: la pieza %s tiene %d regiones y el Character System valida el catálogo candidato.")         \
  X(INVALID, "No valida:")                                                                                        \
  X(MORE_PROBLEMS, "y %d problemas más, en la Consola.")                                                          \
  X(STALE, "La hoja cambió después de validarla.")                                                                \
  X(SHEET_PIXEL, "Píxel %d, %d")                                                                                  \
  X(SHEET_CELL, "  ·  celda %d")                                                                                  \
  X(SHEET_ZOOM, "Zoom %g×")                                                                                       \
  X(SHEET_SEPARATOR, "  ·  ")                                                                                     \
  /* Vista previa (5B.3) */                                                                                       \
  X(PANEL_PREVIEW, "Vista previa")                                                                                \
  X(PREVIEW_NONE, "Valida una hoja en el panel Importación para verla con el compositor del motor.")             \
  X(PREVIEW_PLAY, "Reproducir")                                                                                   \
  X(PREVIEW_PAUSE, "Pausa")                                                                                       \
  X(PREVIEW_STEP, "Paso")                                                                                         \
  X(PREVIEW_RESTART, "Reiniciar")                                                                                 \
  X(PREVIEW_ALL_VIEWS, "Todas las vistas del selector")                                                           \
  X(PREVIEW_SOCKETS, "Sockets")                                                                                   \
  X(PREVIEW_VARIANT, "Variante")                                                                                  \
  X(PREVIEW_CHANNEL, "Canal")                                                                                     \
  X(PREVIEW_FROM_PRIMARY, "Color principal")                                                                      \
  X(PREVIEW_FROM_PRIMARY_HINT, "Da al canal el color principal del panel Colores; elige antes una muestra de la paleta.") \
  X(PREVIEW_TOGETHER, "Ensamblada en su definición con:")                                                         \
  X(PREVIEW_ASSEMBLE, "Con las otras piezas")                                                                     \
  X(PREVIEW_ALONE, "Se ve sola; con las otras piezas de su definición no valida:")                               \
  X(PREVIEW_STALE, "Muestra una revisión anterior de la hoja: vuelve a validarla.")                              \
  X(PREVIEW_FAILED, "La última validación falló: la vista previa es la de la anterior que valió.")             \
  /* Publicar (5B.4) */                                                                                           \
  X(PUBLISH, "Publicar...")                                                                                       \
  X(PUBLISH_CONFIRM, "Publicar")                                                                                  \
  X(PUBLISH_PLAN, "La pieza %s irá a %s@%s, una versión nueva del catálogo (ahora %s): un atlas de %d × %d con %d regiones y %d dibujos distintos.") \
  X(PUBLISH_FILES, "%d archivos nuevos y %d copiados de la versión actual, que no cambia.")                      \
  X(PUBLISH_DESCRIPTOR, "Al terminar, el descriptor de %s apuntará a la versión nueva.")                         \
  X(PUBLISH_SKIPPED, "Se salta la versión %s: ya está en Content/ con otro contenido y no se toca.")              \
  X(PUBLISH_RESUMED, "La versión %s ya está en Content/ con estos mismos bytes, de un intento anterior: se aprovecha.") \
  X(PUBLISHED, "Publicada en %s@%s; %s ya la usa.")                                                               \
  X(PUBLISH_FAILED, "No se publicó:")                                                                             \
  X(PUBLISH_RETRY, "Otro escritor cambió el descriptor o el catálogo: vuelve a validar y a publicar.")           \
  X(PUBLISH_INSTALLED, "La versión nueva quedó en Content/ sin usarse; repetir la publicación la aprovecha.")     \
  X(PUBLISH_NO_GENERATOR, "Este editor no tiene el catálogo de ae-project: no puede editar el descriptor.")        \
  X(PART_FROM_CANVAS, "Crear pieza desde el lienzo")                                                              \
  X(PART_FROM_LAYERS, "Crear pieza por capas")                                                                    \
  X(PART_FROM_LAYERS_HINT, "Cada capa visible pasa a ser un fragmento, en el orden del dibujo. Una capa que se llama como una capa del rig va a esa capa.")

namespace AeCharacterLab::Strings {
#define AE_CHARACTERLAB_STRING_CONSTANT(name, text) inline constexpr const char *name = text;
  AE_CHARACTERLAB_STRINGS(AE_CHARACTERLAB_STRING_CONSTANT)
#undef AE_CHARACTERLAB_STRING_CONSTANT

  // Todos los textos, en el orden de la tabla: la prueba comprueba que las fuentes del editor los cubren.
#define AE_CHARACTERLAB_STRING_ENTRY(name, text) text,
  inline constexpr const char *const ALL[] = {AE_CHARACTERLAB_STRINGS(AE_CHARACTERLAB_STRING_ENTRY)};
#undef AE_CHARACTERLAB_STRING_ENTRY
} // namespace AeCharacterLab::Strings
