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
  X(PART_FROM_LAYERS_HINT, "Cada capa visible pasa a ser un fragmento, en el orden del dibujo. Una capa que se llama como una capa del rig va a esa capa.") \
  /* Personaje (5C.1) */                                                                                          \
  X(PANEL_APPEARANCE, "Personaje")                                                                                \
  X(APPEARANCE_NO_CATALOG, "El catálogo del proyecto no valida: el panel Personajes dice por qué.")               \
  X(APPEARANCE_NO_DEFINITION, "El catálogo no tiene ninguna definición con rig 2D.")                              \
  X(APPEARANCE_FAMILY, "Familia")                                                                                 \
  X(APPEARANCE_DEFINITION, "Definición")                                                                          \
  X(APPEARANCE_ACTOR, "Actor %d")                                                                                 \
  X(APPEARANCE_ACTORS_HINT, "Dos actores sobre el mismo catálogo, cada uno con su apariencia: aplicar a uno no cambia el otro.") \
  X(APPEARANCE_TAB_LOOK, "Apariencia")                                                                            \
  X(APPEARANCE_TAB_COVERAGE, "Cobertura")                                                                         \
  X(APPEARANCE_TAB_ACCEPT, "Piezas admitidas")                                                                    \
  X(APPEARANCE_REQUIRED, "%s (obligatorio)")                                                                      \
  X(APPEARANCE_OPTIONAL, "%s (opcional)")                                                                         \
  X(APPEARANCE_PART, "Pieza")                                                                                     \
  X(APPEARANCE_NO_PART, "(ninguna)")                                                                              \
  X(APPEARANCE_VISIBLE, "Visible")                                                                                \
  X(APPEARANCE_LOCKED, "Esta pieza no se puede ocultar: «Aplicar» lo rechaza.")                                  \
  X(APPEARANCE_APPLY, "Aplicar")                                                                                  \
  X(APPEARANCE_PENDING, "Hay cambios sin aplicar: los actores muestran lo último aplicado.")                     \
  X(APPEARANCE_REJECTED, "No se aplicó: el Character System la rechaza.")                                         \
  X(APPEARANCE_REJECT_SLOT, "Slot %s, regla %s: %s")                                                              \
  X(APPEARANCE_REJECT, "Regla %s: %s")                                                                            \
  X(APPEARANCE_REBASED, "El catálogo pasó a %s y los actores conservan su apariencia.")                          \
  X(APPEARANCE_RESET, "El catálogo pasó a %s y la apariencia del actor %d no valida en él: vuelve a la inicial.") \
  X(APPEARANCE_ACTION, "Acción")                                                                                  \
  X(APPEARANCE_VIEW, "Vista")                                                                                     \
  X(APPEARANCE_FRAME, "Cuadro %d de %d")                                                                          \
  X(SOURCE_OWN, "propia")                                                                                         \
  X(SOURCE_MIRROR, "espejo de %s")                                                                                \
  X(SOURCE_FROM, "sustituta (%s)")                                                                                \
  X(SOURCE_NONE, "sin arte")                                                                                      \
  X(APPEARANCE_COVERAGE, "Validar la cobertura")                                                                  \
  X(APPEARANCE_COVERAGE_HINT, "Cada acción y cada vista del selector con lo aplicado al actor: dibujo propio, espejo o sustituta autorizada.") \
  X(APPEARANCE_COVERAGE_OK, "Actor %d: %d acciones por %d vistas, todas resueltas (%d propias, %d con espejo, %d sustitutas).") \
  X(APPEARANCE_COVERAGE_FAILED, "Actor %d: faltan vistas.")                                                       \
  X(APPEARANCE_COVERAGE_ROW, "%s (clip %s, %d cuadros)")                                                          \
  X(APPEARANCE_ACCEPT_HINT, "Marca las piezas publicadas que puede llevar cada slot. Lo que ya admite no se quita: la versión nueva es MINOR y solo amplía.") \
  X(APPEARANCE_FALLBACK, "Reserva")                                                                               \
  X(APPEARANCE_NO_COMPATIBLE, "Ninguna otra pieza del catálogo encaja en este slot (slot, familia y rig).")       \
  X(APPEARANCE_PUBLISH, "Publicar la definición...")                                                              \
  X(APPEARANCE_PUBLISH_PLAN, "La definición %s irá a %s@%s, una versión nueva del catálogo (ahora %s). El Character System ya la validó entera, con su cobertura.") \
  X(APPEARANCE_PUBLISH_SLOT, "%s admitirá %s; nuevas: %s.")                                                       \
  X(APPEARANCE_PUBLISH_FALLBACK, "%s tendrá de reserva %s.")                                                      \
  /* Guardar, abrir y migrar apariencias (5C.2) */                                                                \
  X(APPEARANCE_TAB_SAVED, "Guardadas")                                                                            \
  X(SAVE_HINT, "Guarda lo aplicado al actor en un slot de SaveManager de la raíz (Content/Slots/): el juego lo lee sin CharacterLab.") \
  X(SAVE_NAME, "Nombre")                                                                                          \
  X(SAVE, "Guardar")                                                                                              \
  X(SAVE_PENDING, "Hay cambios sin aplicar: se guarda lo último aplicado.")                                      \
  X(SAVE_EXISTS, "Ya hay una apariencia guardada con ese nombre.")                                                \
  X(SAVE_REPLACE, "Sustituir")                                                                                    \
  X(SAVED_AS, "Guardada en el slot %s.")                                                                          \
  X(SAVED_LIST, "Guardadas en este proyecto")                                                                     \
  X(SAVED_NONE, "Todavía no hay apariencias guardadas en este proyecto.")                                         \
  X(SAVED_OPENED, "%s: %s@%s, definición %s.")                                                                    \
  X(SAVED_UNREADABLE, "No se puede abrir:")                                                                       \
  X(SAVED_FOREIGN, "Es de otro catálogo, %s@%s; este proyecto usa %s.")                                           \
  X(SAVED_INVALID, "No valida con el catálogo actual:")                                                           \
  X(SAVED_OTHER_DEFINITION, "Es de la definición %s y el actor usa %s.")                                          \
  X(SAVED_SAME, "Igual que el actor %d.")                                                                         \
  X(SAVED_DIFFERS, "Diferencias con el actor %d:")                                                                \
  X(SAVED_SLOT_DIFF, "%s: guardada %s; actor %s")                                                                 \
  X(SAVED_EMPTY, "(vacío)")                                                                                       \
  X(SAVED_HIDDEN, "oculta")                                                                                       \
  X(SAVED_APPLY, "Aplicar al actor %d")                                                                           \
  X(SAVED_OLD_VERSION, "Guardada con %s@%s; el proyecto usa %s@%s.")                                              \
  X(MIGRATE, "Migrar...")                                                                                         \
  X(MIGRATION_STEPS, "Pasos de migración: %s.")                                                                   \
  X(MIGRATION_NONE, "Los IDs no cambian: solo la versión del catálogo.")                                          \
  X(MIGRATION_HINT, "La copia migrada solo se guarda al aceptarla; el original queda aparte, en .ae-characterlab.") \
  X(MIGRATION_ACCEPT, "Aceptar y guardar")                                                                        \
  X(MIGRATION_FAILED, "No se puede migrar:")                                                                      \
  X(MIGRATED, "Migrada a %s@%s y guardada; el original está en %s.")                                              \
  X(KIND_DEFINITION, "definición")                                                                                \
  X(KIND_SLOT, "slot")                                                                                            \
  X(KIND_PART, "pieza")                                                                                           \
  X(KIND_VARIANT, "variante")                                                                                     \
  X(KIND_VERSION, "versión")                                                                                      \
  /* Ficha de pieza (5C.3) */                                                                                     \
  X(PANEL_PART, "Pieza")                                                                                          \
  X(PART_CHOOSE, "Pieza")                                                                                         \
  X(PART_NONE, "Elige una pieza")                                                                                 \
  X(PART_IMPORTED_TAG, "(importada)")                                                                             \
  X(PART_PICK, "Elige una pieza del catálogo para ver su ficha.")                                                 \
  X(PART_IDENTITY, "Identidad")                                                                                   \
  X(PART_IDENTITY_LINE, "%s: slot %s, familias %s.")                                                              \
  X(PART_RIGS, "Dibujada para: %s. Espejo: %s. Tapa: %s.")                                                        \
  X(ANSWER_YES, "sí")                                                                                             \
  X(ANSWER_NO, "no")                                                                                              \
  X(PART_EXCLUDES, "No se lleva con: %s.")                                                                        \
  X(PART_IMPORTED, "Viene de un catálogo importado: se edita en el suyo.")                                        \
  X(CARD_CHANNELS, "Canales y visibilidad")                                                                       \
  X(PART_NEW_VARIANT, "nueva variante")                                                                           \
  X(PART_NEW_CHANNEL, "nuevo canal")                                                                              \
  X(PART_ADD, "Añadir")                                                                                           \
  X(PART_BAD_ID, "'%s' no es un ID válido: minúsculas, dígitos, '.', '_' y '-', empezando por letra.")            \
  X(PART_TAKEN, "La pieza ya tiene '%s'.")                                                                        \
  X(PART_HIDEABLE, "Se puede ocultar")                                                                            \
  X(PART_FRAGMENTS, "Fragmentos")                                                                                 \
  X(PART_FRAGMENT_LINE, "%s: capa %s, socket %s, variantes %s")                                                   \
  X(PART_ALL_VARIANTS, "todas")                                                                                   \
  X(PART_POSE, "%s %s: %d cuadros, pivote %d, %d")                                                                \
  X(PART_POSE_VARIES, "%s %s: %d cuadros, pivote %d, %d en el primero (cambia)")                                  \
  X(PART_COVERAGE, "Cobertura")                                                                                   \
  X(PART_NO_RIG, "Ningún rig del catálogo encaja con la pieza.")                                                  \
  X(PART_DEPENDENTS, "Dependencias")                                                                              \
  X(PART_ACCEPTED_BY, "La admiten: %s.")                                                                          \
  X(PART_WORN_BY, "La llevan las apariencias guardadas: %s.")                                                     \
  X(PART_EDIT_ART, "Editar el arte en la mesa")                                                                   \
  X(PART_EDIT_ART_HINT, "Abre su página en Importación con cada cuadro, su pivote y su etiqueta; al publicar sustituye a la pieza del mismo ID.") \
  X(PART_PUBLISH, "Publicar cambios...")                                                                          \
  X(PART_DISCARD, "Descartar cambios")                                                                            \
  X(PART_PLAN, "La pieza %s irá a %s@%s, una versión %s nueva del catálogo (ahora %s). El Character System ya la validó entera.") \
  X(PART_IMPACT, "Impacto: slots de definiciones que la admiten, %d; apariencias guardadas que la llevan, %d. Siguen abriéndose y migran por el paso nuevo.") \
  X(PART_ADDED, "Añade: %s.")                                                                                     \
  X(PUBLISH_PLAN_EDIT, "La pieza %s sustituirá a la publicada en %s@%s, una versión %s nueva del catálogo (ahora %s): un atlas de %d × %d con %d regiones y %d dibujos distintos.") \
  X(PUBLISH_EDITS, "Esta hoja edita la pieza publicada %s: publicarla crea una versión nueva y la anterior no cambia.") \
  /* Inspeccionar el equipo (5C.4) */                                                                             \
  X(INSPECT, "Inspeccionar")                                                                                      \
  X(INSPECT_FEET, "Pies en el mundo")                                                                             \
  X(INSPECT_VIEW, "Actor %d, vista %s (%s), cuadro %d:")                                                          \
  X(INSPECT_SOCKETS, "Sockets")                                                                                   \
  X(INSPECT_POINT, "(%g, %g)")                                                                                    \
  X(INSPECT_FRAGMENTS, "Fragmentos, de atrás adelante")                                                           \
  X(INSPECT_FRAGMENT, "Pieza / fragmento")                                                                        \
  X(INSPECT_LAYER, "Capa")                                                                                        \
  X(INSPECT_REGION, "Región")                                                                                     \
  X(INSPECT_CORNER, "Esquina")                                                                                    \
  X(INSPECT_RECT, "%d, %d, %d × %d")                                                                              \
  X(INSPECT_FLIPPED, ", reflejado")                                                                               \
  /* Pasos del historial de un rig (5D.2) */                                                                      \
  X(STEP_ADD_SOCKET, "Nuevo socket")                                                                              \
  X(STEP_RENAME_SOCKET, "Renombrar socket")                                                                       \
  X(STEP_SOCKET_PARENT, "Cambiar el padre")                                                                       \
  X(STEP_REMOVE_SOCKET, "Quitar socket")                                                                          \
  X(STEP_ADD_RIG_LAYER, "Nueva capa del rig")                                                                     \
  X(STEP_REMOVE_RIG_LAYER, "Quitar capa del rig")                                                                 \
  X(STEP_LAYER_ORDER, "Orden de capas")                                                                           \
  X(STEP_ADD_ACTION, "Nueva acción")                                                                              \
  X(STEP_REMOVE_ACTION, "Quitar acción")                                                                          \
  X(STEP_AUTHOR_VIEW, "Nueva vista")                                                                              \
  X(STEP_REMOVE_VIEW, "Quitar vista")                                                                             \
  X(STEP_FALLBACK, "Alternativa de vista")                                                                        \
  X(STEP_REMOVE_FALLBACK, "Quitar alternativa")                                                                   \
  X(STEP_MOVE_SOCKET, "Mover socket")                                                                             \
  X(STEP_COPY_FRAME, "Copiar cuadro")                                                                             \
  X(STEP_ADD_JOINT, "Nueva articulación")                                                                         \
  X(STEP_REMOVE_JOINT, "Quitar articulación")                                                                     \
  X(STEP_JOINT_LIMITS, "Rango de articulación")                                                                  \
  /* Panel Rig (5D.2) */                                                                                          \
  X(PANEL_RIG, "Rig")                                                                                             \
  X(RIG_CHOOSE, "Rig")                                                                                            \
  X(RIG_NONE, "Ninguno")                                                                                          \
  X(RIG_TAG_PUBLISHED, "(publicado)")                                                                             \
  X(RIG_TAG_DRAFT, "(borrador)")                                                                                  \
  X(RIG_TAG_EDITED, "(publicado, con borrador)")                                                                  \
  X(RIG_NEW, "Nuevo rig...")                                                                                      \
  X(RIG_CLOSE, "Cerrar rig")                                                                                      \
  X(RIG_NEW_TITLE, "Rig nuevo")                                                                                   \
  X(RIG_ID, "ID")                                                                                                 \
  X(RIG_ID_RULE, "Minúsculas sin tilde, números, punto, guion y guion bajo; empieza por letra. Lo normal, con su versión: leg.v1.") \
  X(RIG_CANVAS, "Lienzo (ancho, alto)")                                                                           \
  X(RIG_FEET, "Pies (x, y)")                                                                                      \
  X(RIG_DIRECTIONS, "Direcciones:")                                                                               \
  X(RIG_PROJECTION, "Proyección")                                                                                 \
  X(RIG_PICK, "Elige un rig del catálogo para editarlo, o crea uno nuevo.")                                       \
  X(RIG_OPEN_LINE, "Abierto: %s · lienzo de %d × %d · pies en %d, %d · %d direcciones · %s")                      \
  X(RIG_TAB_SKELETON, "Esqueleto")                                                                                \
  X(RIG_TAB_LAYERS, "Capas")                                                                                      \
  X(RIG_TAB_ACTIONS, "Acciones")                                                                                  \
  X(RIG_TAB_JOINTS, "Articulaciones")                                                                             \
  X(RIG_TAB_PUBLISH, "Validar y publicar")                                                                        \
  X(RIG_NEW_SOCKET, "Socket nuevo, hijo del elegido")                                                             \
  X(RIG_SOCKET_NAME, "nombre")                                                                                    \
  X(RIG_ADD_CHILD, "Añadir hijo")                                                                                 \
  X(RIG_POSITION, "Posición en %s %s, cuadro %d")                                                                 \
  X(RIG_NO_FRAME, "Dibuja una vista de la acción en Acciones para colocar sus sockets.")                          \
  X(RIG_RENAME, "Renombrar")                                                                                      \
  X(RIG_PARENT, "Padre")                                                                                          \
  X(RIG_NO_PARENT, "(raíz)")                                                                                      \
  X(RIG_REMOVE_SOCKET, "Quitar socket")                                                                           \
  X(RIG_REMOVE, "Quitar")                                                                                         \
  X(RIG_LAYER_NAME, "capa nueva")                                                                                 \
  X(RIG_ADD_LAYER, "Añadir capa")                                                                                 \
  X(RIG_ORDER, "Orden en la vista %s, de atrás adelante")                                                         \
  X(RIG_NO_ORDER, "Esta vista no tiene orden de capas propio.")                                                   \
  X(RIG_GIVE_ORDER, "Darle orden con todas las capas")                                                            \
  X(RIG_CLEAR_ORDER, "Quitar el orden de esta vista")                                                             \
  X(RIG_ACTION_LINE, "%s: clip %s, %d cuadros")                                                                   \
  X(RIG_NEW_ACTION, "Acción nueva")                                                                               \
  X(RIG_ACTION_NAME, "acción")                                                                                    \
  X(RIG_CLIP, "clip")                                                                                             \
  X(RIG_CLIP_LINE, "%s (%d cuadros)")                                                                             \
  X(RIG_ADD_ACTION, "Añadir acción")                                                                              \
  X(RIG_REMOVE_ACTION, "Quitar acción")                                                                           \
  X(RIG_VIEWS, "Vistas de %s")                                                                                    \
  X(RIG_VIEW_OWN, "dibujada, %d cuadros")                                                                         \
  X(RIG_VIEW_MIRROR, "espejo de %s")                                                                              \
  X(RIG_VIEW_FROM, "usa %s")                                                                                      \
  X(RIG_VIEW_NONE, "sin pose")                                                                                    \
  X(RIG_AUTHOR_VIEW, "Dibujar esta vista")                                                                        \
  X(RIG_NO_CLIP, "El clip %s no está en el catálogo.")                                                            \
  X(RIG_REMOVE_VIEW, "Quitar esta vista")                                                                         \
  X(RIG_MIRROR_OF, "Espejo de %s")                                                                                \
  X(RIG_USE_VIEW, "Usar la vista")                                                                                \
  X(RIG_REMOVE_FALLBACK, "Quitar alternativa")                                                                    \
  X(RIG_JOINTS_HINT, "Una articulación mide el ángulo entre el hueso que llega de su padre y el que sale hacia un hijo: 0 es recto. El escenario no deja arrastrar fuera del rango y la validación comprueba cada cuadro.") \
  X(RIG_JOINT_LINE, "%s, de %s hacia %s")                                                                         \
  X(RIG_BEND, "Ahora: %.1f grados")                                                                               \
  X(RIG_DEGENERATE, "En este cuadro un hueso no tiene largo.")                                                    \
  X(RIG_RANGE, "Rango en %s")                                                                                     \
  X(RIG_FREE, "Sin rango")                                                                                        \
  X(RIG_UNLIMITED, "sin rango")                                                                                   \
  X(RIG_REMOVE_JOINT, "Quitar articulación")                                                                      \
  X(RIG_NEW_JOINT, "Articulación nueva")                                                                          \
  X(RIG_JOINT_NEEDS, "Elige en Esqueleto un socket con padre y con hijos.")                                       \
  X(RIG_JOINT_AT, "En %s, entre el hueso que llega de %s y el que sale hacia:")                                   \
  X(RIG_JOINT_TOWARD, "Hijo")                                                                                     \
  X(RIG_ADD_JOINT, "Añadir articulación")                                                                         \
  X(RIG_OUTSIDE_TITLE, "Cuadros fuera de rango")                                                                  \
  X(RIG_ALL_INSIDE, "Todas las articulaciones están dentro de su rango.")                                         \
  X(RIG_OUTSIDE, "%s %s, cuadro %d: %s se dobla %.1f grados")                                                     \
  X(RIG_OUTSIDE_DEGENERATE, "%s %s, cuadro %d: %s tiene un hueso sin largo")                                      \
  X(RIG_VALIDATE, "Validar con el Character System")                                                              \
  X(RIG_VALID, "El Character System valida el rig en un catálogo candidato, con las definiciones que lo usan.")   \
  X(RIG_INVALID, "El rig no valida:")                                                                             \
  X(RIG_STALE, "Hay cambios desde la última validación.")                                                         \
  X(RIG_PUBLISH, "Publicar el rig...")                                                                            \
  X(RIG_PLAN, "El rig %s irá a %s@%s, una versión %s nueva del catálogo (ahora %s). El Character System ya la validó entera.") \
  X(RIG_PLAN_EDIT, "Sustituye al rig publicado con el mismo ID; la versión anterior no cambia.")                  \
  X(RIG_ADDED, "Añade: %s.")                                                                                      \
  X(RIG_USERS, "Lo usan las definiciones: %s.")                                                                   \
  X(RIG_NO_ACTION, "Añade una acción en Acciones para dibujar sus poses.")                                        \
  X(RIG_STAGE_ACTION, "Acción")                                                                                   \
  X(RIG_STAGE_VIEW, "Vista")                                                                                      \
  X(RIG_FRAME, "Cuadro %d de %d")                                                                                 \
  X(RIG_COPY_PREVIOUS, "Copiar el cuadro anterior")                                                               \
  X(RIG_WITH_CHILDREN, "Mover con sus hijos")                                                                     \
  X(RIG_ONION, "Cuadro anterior en tenue")                                                                        \
  X(RIG_NO_POSE, "La vista %s de %s no tiene pose: dibújala o dale una alternativa en Acciones.")                 \
  X(RIG_SHOWS_FALLBACK, "La vista %s de %s no tiene pose propia (%s): se ve y no se edita.")                      \
  X(RIG_DRAG_HINT, "Arrastra un socket para moverlo; el botón derecho o Esc cancelan el arrastre.")               \
  X(RIG_HOVER, "Píxel %d, %d")                                                                                    \
  X(RIG_AT, "%s en %d, %d")                                                                                       \
  /* Piezas sobre el rig (5D.3) */                                                                                \
  X(PART_ON_RIG, "Sobre el rig %s")                                                                               \
  X(PART_HIDES_LAYERS, "Mientras se ve, tapa estas capas de otras piezas:")                                       \
  X(PART_UNIONS, "Uniones: sus dibujos llegan a %s.")                                                             \
  X(PART_NO_UNIONS, "ningún otro socket")                                                                         \
  X(PART_UNION_HINT, "Una unión dice qué punto de cada dibujo toca otro socket, como el muslo en la rodilla. La validación la comprueba en cada cuadro, hasta 1 px.") \
  X(PART_UNION_TO, "Unir a")                                                                                      \
  X(PART_UNION_PICK, "socket")                                                                                    \
  X(PART_UNION_ADD, "Unir")                                                                                       \
  X(PART_UNION_DROP, "Quitar la unión con %s")                                                                    \
  X(PART_UNION_AFTER_SOCKET, "Publica antes el socket nuevo del fragmento: la unión se mide desde él.")           \
  X(PART_DRAWINGS, "Dibujo de cada cuadro")                                                                       \
  X(PART_FRAME, "Cuadro %d")                                                                                      \
  X(PART_NO_DRAWING, "El fragmento no se dibuja en la vista %s de %s.")                                           \
  X(PART_FILL_WITH, "Dibujo")                                                                                     \
  X(PART_FILL, "Usar en todos los cuadros")                                                                       \
  X(PART_POSE_REMOVE, "Dejar de dibujarlo en esta vista")                                                         \
  X(PART_NO_CLIP, "El rig no tiene la acción %s.")                                                                \
  X(ACCEPT_REQUIRED, "Obligatorio")                                                                               \
  X(ACCEPT_REQUIRED_HINT, "Un slot obligatorio nunca queda vacío y lleva una pieza de reserva. Puede pasar a opcional; volverlo obligatorio es un cambio MAJOR.") \
  X(ACCEPT_BECOMES_OPTIONAL, "%s pasa a opcional: puede quedar sin pieza.")                                       \
  X(RIG_COMMON_SOCKETS, "Habituales")                                                                             \
  X(RIG_SOCKET_FRAGMENTS, "Fragmentos unidos a este socket: %s.")                                                 \
  X(RIG_SHOW_PIECES, "Ver piezas")                                                                                \
  X(RIG_PIECES_OF, "Definición")                                                                                  \
  X(RIG_PIECES_STALE, "Valida el rig para ver sus piezas con el compositor del motor.")                           \
  X(RIG_PIECES_NONE, "Ninguna definición del catálogo usa este rig todavía: no hay piezas que ver.")              \
  X(RIG_PIECES_INVALID, "El rig no valida: sus problemas están en «Validar y publicar».")                         \
  X(RIG_PIECES_VALIDATE, "Validar ahora")                                                                         \
  X(RIG_UNIONS_TITLE, "Uniones abiertas")                                                                         \
  X(RIG_UNIONS_OK, "Las uniones de las piezas cierran en todos los cuadros.")                                     \
  X(RIG_UNION_OPEN, "%s %s, cuadro %d: %s.%s termina a %d px de %s")                                              \
  /* Plantillas de rig y biblioteca de esqueletos (5D.4) */                                                       \
  X(RIG_TEMPLATE_TITLE, "Plantilla")                                                                              \
  X(RIG_TEMPLATE_HINT, "Guardar el rig como plantilla lo publica en el catálogo con otro ID, para derivar de él los rigs de otros personajes con la misma revisión, escala y árbol de sockets. Una plantilla publicada ya no cambia.") \
  X(RIG_TEMPLATE_ID, "ID de la plantilla")                                                                        \
  X(RIG_TEMPLATE_SAVE, "Guardar como plantilla...")                                                               \
  X(RIG_TEMPLATE_PLAN, "La plantilla %s irá a %s@%s, una versión MINOR nueva del catálogo (ahora %s). El Character System ya la validó entera.") \
  X(RIG_DERIVED_FROM, "Deriva de la plantilla %s: conserva su árbol de sockets, y lo demás se edita sin tocarla.") \
  X(RIG_LIBRARY, "Biblioteca de esqueletos")                                                                      \
  X(RIG_LIBRARY_EMPTY, "El catálogo no publica ninguna plantilla de rig todavía. Abre un rig y guárdalo como plantilla en «Validar y publicar».") \
  X(RIG_LIBRARY_LINE, "%s · revisión %d · escala %d · lienzo de %d × %d · %d sockets · %d direcciones")           \
  X(RIG_LIBRARY_DERIVED, "Rigs que derivan de %s: %s.")                                                           \
  X(RIG_LIBRARY_RIG, "ID del rig derivado")                                                                       \
  X(RIG_DERIVE, "Derivar un rig")                                                                                 \
  X(RIG_LIBRARY_DEFINITION, "Definición")                                                                         \
  X(RIG_LIBRARY_PICK, "elige una")                                                                                \
  X(RIG_APPLY, "Aplicar a la definición...")                                                                      \
  X(RIG_APPLY_PLAN, "La definición %s pasará al rig %s, que deriva de la plantilla %s, en %s@%s, una versión MINOR nueva del catálogo (ahora %s). El Character System ya validó su cobertura.") \
  X(RIG_APPLY_NEW_RIG, "El rig %s nace con todo lo de la plantilla; después se edita como cualquier rig, sin tocarla.") \
  /* Línea de tiempo (5E.2) */                                                                                    \
  X(STEP_SET_CLIP, "Cambiar clip")                                                                                \
  X(STEP_INSERT_FRAME, "Duplicar cuadro")                                                                         \
  X(STEP_REMOVE_FRAME, "Quitar cuadro")                                                                           \
  X(STEP_PASTE_FRAME, "Pegar pose")                                                                               \
  X(STEP_SET_MOTION, "Cambiar movimiento")                                                                        \
  X(STEP_MEASURE_BONES, "Medir huesos")                                                                           \
  X(STEP_CLEAR_BONES, "Quitar rangos de huesos")                                                                  \
  X(STEP_NEW_ACTION, "Acción nueva con su clip")                                                                  \
  X(RIG_TAB_TIMELINE, "Línea de tiempo")                                                                          \
  X(RIG_TIMELINE_CLIP, "«%s» reproduce el clip %s: %d cuadros a %s FPS, %s.")                                     \
  X(RIG_CLIP_LOOPS, "en bucle")                                                                                   \
  X(RIG_CLIP_ONCE, "una vez")                                                                                     \
  X(RIG_CLIP_EDITED, "Clip en edición: se publica con el rig.")                                                   \
  X(RIG_CLIP_PUBLISHED, "Clip como está publicado.")                                                              \
  X(RIG_FRAMES_TITLE, "Cuadros")                                                                                  \
  X(RIG_FRAMES_SHARED, "Duplicar o quitar un cuadro lo hace en todas las vistas de las acciones que usan el clip; las piezas lo siguen al publicar.")\
  X(RIG_FRAME_DUPLICATE, "Duplicar cuadro")                                                                       \
  X(RIG_FRAME_REMOVE, "Quitar cuadro")                                                                            \
  X(RIG_POSE_COPY, "Copiar pose")                                                                                 \
  X(RIG_POSE_PASTE, "Pegar pose")                                                                                 \
  X(RIG_POSE_COPIED, "Copiada: %s %s, cuadro %d.")                                                                \
  X(RIG_CLIP_FPS, "FPS")                                                                                          \
  X(RIG_CLIP_LOOP, "En bucle")                                                                                    \
  X(RIG_MARKS_TITLE, "Marcas")                                                                                    \
  X(RIG_MARKS_HINT, "Una marca de entrada sale al empezar la acción; una de cruce, cada vez que la reproducción llega a su cuadro.")\
  X(RIG_MARKS_NONE, "El clip no emite marcas.")                                                                   \
  X(RIG_MARK_ENTRY, "al empezar: %s")                                                                             \
  X(RIG_MARK_CROSS, "cuadro %d: %s")                                                                              \
  X(RIG_MARK_NAME, "marca")                                                                                       \
  X(RIG_MARK_ADD, "Marca en este cuadro")                                                                         \
  X(RIG_MARK_ADD_ENTRY, "Marca de entrada")                                                                       \
  X(RIG_MARKS_EMITTED, "Emitidas al reproducir: %s")                                                              \
  X(RIG_MOTION_TITLE, "Movimiento")                                                                               \
  X(RIG_MOTION_HINT, "El avance es lo que se mueve el personaje en la escena en un ciclo de la acción. Un apoyo es un socket que se queda quieto unos cuadros, como un pie en el suelo. La validación comprueba los dos en cada cuadro.")\
  X(RIG_MOTION_ADVANCES, "Avanza en la vista %s")                                                                 \
  X(RIG_MOTION_ADVANCE, "px por ciclo (x, y)")                                                                    \
  X(RIG_SUPPORT_LINE, "%s quieto del cuadro %d al %d")                                                            \
  X(RIG_SUPPORT_RANGE, "Del cuadro al cuadro")                                                                    \
  X(RIG_SUPPORT_ADD, "Apoyo de %s")                                                                               \
  X(RIG_SILHOUETTE, "Silueta estable")                                                                            \
  X(RIG_SILHOUETTE_RANGE, "px de ancho y de alto que puede cambiar")                                              \
  X(RIG_BONES_TITLE, "Huesos")                                                                                    \
  X(RIG_BONES_HINT, "Medir huesos anota cuánto mide cada hueso en las poses dibujadas de cada vista, con un margen. La validación avisa del cuadro en que uno se sale.")\
  X(RIG_BONES_COUNT, "Huesos con rango: %d.")                                                                     \
  X(RIG_BONES_MARGIN, "Margen (px)")                                                                              \
  X(RIG_BONES_MEASURE, "Medir huesos")                                                                            \
  X(RIG_BONES_CLEAR, "Quitar rangos")                                                                             \
  X(RIG_REVIEW_TITLE, "Revisión visual")                                                                          \
  X(RIG_REVIEW_HINT, "La hoja de contacto pone en fila los cuadros de la acción en la vista del escenario. Con el rig validado sale el borrador y, encima, lo publicado, para compararlos.")\
  X(RIG_REVIEW_OF, "Definición")                                                                                  \
  X(RIG_REVIEW_SCALE, "Escala")                                                                                   \
  X(RIG_REVIEW_EXPORT, "Exportar hoja de contacto")                                                               \
  X(RIG_NEW_CLIP, "(clip nuevo)")                                                                                 \
  X(RIG_NEW_CLIP_FRAMES, "Cuadros")                                                                               \
  X(RIG_NEW_CLIP_HINT, "El clip nuevo se llama como la acción y se publica con el rig.")                          \
  X(RIG_CLIP_TAKEN, "El catálogo ya tiene un clip %s: elígelo en la lista o da otro nombre a la acción.")         \
  X(RIG_PLAN_NOTE, "Con el rig: %s")                                                                              \
  X(STEP_PIECE_FRAMES, "Cambiar dibujo de pieza")                                                                 \
  X(RIG_PIECE_TRACKS_TITLE, "Piezas en este cuadro")                                                              \
  X(RIG_PIECE_TRACKS_HINT, "El dibujo que usa cada pieza en el cuadro del escenario. Lo que se elige aquí se publica en la pieza junto con el rig, y sus uniones se validan con las poses nuevas.")\
  X(RIG_PIECE_TRACKS_NONE, "Ninguna pieza dibuja esta vista sobre el rig publicado.")                             \
  X(RIG_PIECE_ALL, "En todos los cuadros")                                                                        \
  X(STEP_DERIVE_CLIP, "Derivar plantilla de clip")                                                                \
  X(RIG_CLIP_TEMPLATE_TITLE, "Plantilla de clip")                                                                 \
  X(RIG_CLIP_TEMPLATE_HINT, "Guardar la acción como plantilla la publica en el catálogo con su clip, sus poses y su movimiento, para derivarla en otros rigs con la misma revisión, la misma escala y sus sockets. La acción no cambia, y la plantilla ya no se edita.")\
  X(RIG_CLIP_TEMPLATE_SAVE, "Guardar como plantilla de clip...")                                                  \
  X(RIG_CLIP_TEMPLATE_PLAN, "La acción %s se guardará como la plantilla de clip %s en %s@%s, una versión MINOR nueva desde %s.")\
  X(RIG_CLIP_DERIVED, "Deriva de la plantilla %s, de %s.")                                                        \
  X(RIG_CLIP_DERIVE_HINT, "Nace una acción con el nombre de arriba y un clip propio que cita la plantilla. Después se edita sin tocarla.")\
  X(RIG_CLIP_DERIVE_PICK, "(plantilla de clip)")                                                                  \
  X(RIG_CLIP_DERIVE_LINE, "%s: %d cuadros a %s FPS, %d sockets")                                                  \
  X(RIG_CLIP_DERIVE, "Derivar")                                                                                   \
  X(PANEL_LIBRARY, "Biblioteca")                                                                                  \
  X(LIBRARY_HINT, "Los recursos del catálogo del proyecto y de los paquetes compartidos de la raíz.")             \
  X(LIBRARY_PACKAGES, "Paquetes compartidos de la raíz: %s.")                                                     \
  X(LIBRARY_PACKAGE_BROKEN, "El paquete %s no valida: %s")                                                        \
  X(LIBRARY_SEARCH, "Buscar")                                                                                     \
  X(LIBRARY_KIND, "Tipo")                                                                                         \
  X(LIBRARY_ALL, "Todos")                                                                                         \
  X(LIBRARY_KIND_ANATOMY, "Piezas anatómicas")                                                                    \
  X(LIBRARY_KIND_CLOTHING, "Ropa y armaduras")                                                                    \
  X(LIBRARY_KIND_WEAPON, "Armas")                                                                                 \
  X(LIBRARY_KIND_ACCESSORY, "Accesorios")                                                                         \
  X(LIBRARY_KIND_RIG, "Esqueletos")                                                                               \
  X(LIBRARY_KIND_CLIP, "Plantillas de animación")                                                                 \
  X(LIBRARY_KIND_PALETTE, "Paletas")                                                                              \
  X(LIBRARY_KIND_FAMILY, "Familias anatómicas")                                                                   \
  X(LIBRARY_KIND_PERSPECTIVE, "Perfiles de perspectiva")                                                          \
  X(LIBRARY_OWN, "del proyecto")                                                                                  \
  X(LIBRARY_NONE, "Nada coincide con la búsqueda.")                                                               \
  X(LIBRARY_COUNT, "%d recursos.")                                                                                \
  X(LIBRARY_DETAIL_PART, "Pieza del slot %s: %d fragmentos y %d dibujos.")                                        \
  X(LIBRARY_DETAIL_RIG, "Esqueleto de revisión %d y escala %d: lienzo de %d × %d, %d sockets, proyección %s.")    \
  X(LIBRARY_DETAIL_CLIP, "Movimiento de %d cuadros a %s FPS para rigs de revisión %d y escala %d: %d sockets, %d vistas.")\
  X(LIBRARY_DETAIL_PALETTE, "Paleta del proyecto: %d colores.")                                                   \
  X(LIBRARY_DETAIL_FAMILY, "Familia anatómica de las definiciones: %s.")                                          \
  X(LIBRARY_DETAIL_PERSPECTIVE, "Perfil de perspectiva de los rigs: %s.")                                         \
  X(LIBRARY_COPY, "Copiar al catálogo...")                                                                        \
  X(LIBRARY_COPY_PLAN, "La plantilla %s de %s se copiará a %s@%s, una versión MINOR nueva desde %s, con su procedencia.")\
  X(LIBRARY_ALIAS, "Alias")                                                                                       \
  X(LIBRARY_IMPORT, "Importar la pieza...")                                                                       \
  X(LIBRARY_IMPORT_PLAN, "La pieza %s de %s quedará disponible como %s en %s@%s, una versión MINOR nueva desde %s. Después se admite en los slots, en el panel Personaje.")\
  X(LIBRARY_PACKAGE_TITLE, "Publicar un paquete compartido")                                                      \
  X(LIBRARY_PACKAGE_HINT, "Un paquete compartido lleva piezas y plantillas de este proyecto a los demás de la raíz. Nace en su propia carpeta de Content/Characters y no cambia este juego. Marca lo que lleva con su casilla.")\
  X(LIBRARY_PACKAGE_ID, "ID del paquete")                                                                         \
  X(LIBRARY_PACKAGE_OWNER, "Carpeta")                                                                             \
  X(LIBRARY_PACKAGE_PICKED, "Marcados: %d piezas y %d plantillas.")                                               \
  X(LIBRARY_PACKAGE_PREPARE, "Preparar el paquete...")                                                            \
  X(LIBRARY_PACKAGE_PLAN, "Nacerá %s@%s en Content/Characters/%s, con %d piezas, %d plantillas y %d archivos.")   \
  X(LIBRARY_PACKAGE_DONE, "Paquete %s@%s publicado.")                                                             \
  X(LIBRARY_IN_PACKAGE, "Al paquete")                                                                             \
  X(LIBRARY_ITEM_LINE, "%s · %s · %s")                                                                            \
  X(LIBRARY_PICK, "Elige un recurso de la lista para ver qué es y cómo se inserta.")                              \
  X(LIBRARY_IN_CATALOG, "El catálogo del proyecto ya publica una plantilla con este ID.")                         \
  X(LIBRARY_IMPORTED_AS, "El proyecto ya la importa: está disponible como %s.")                                   \
  X(LIBRARY_COPY_PALETTE, "Copiar la paleta al proyecto")                                                         \
  X(LIBRARY_PALETTE_COPIED, "Paleta %s copiada de %s.")                                                           \
  X(LIBRARY_UPDATE_HINT, "El proyecto importa %s@%s con el alias %s y el paquete va por la versión %s. Para tomar algo más de él, primero se actualiza la importación.")\
  X(LIBRARY_UPDATE, "Actualizar la importación...")                                                               \
  X(LIBRARY_UPDATE_PLAN, "La importación %s pasará a %s en %s@%s, una versión MINOR nueva desde %s. La anterior sigue legible con la versión del paquete que declara.")\
  X(PART_PROJECTION, "Dibujada para")                                                                             \
  X(PART_PROJECTION_ANY, "(cualquier proyección)")                                                                \
  X(PART_PROJECTION_HINT, "El arte de una perspectiva no vale en un rig de otra: una pieza que dice su proyección solo se admite en definiciones con un rig de esa proyección.")\
  X(VARIANT_NEW, "Nueva variante de perspectiva")                                                                 \
  X(VARIANT_HINT, "Otra variante de la familia es otra definición, con el rig de su proyección. Nace con los slots de esta y, en cada uno, las piezas de la familia dibujadas para esa proyección.")\
  X(VARIANT_ID, "ID de la definición")                                                                            \
  X(VARIANT_RIG, "Rig de la variante")                                                                            \
  X(VARIANT_RIG_PICK, "(elige su rig)")                                                                           \
  X(VARIANT_RIG_LINE, "%s · %s")                                                                                  \
  X(VARIANT_PREPARE, "Preparar la variante...")                                                                   \
  X(VARIANT_PLAN, "La definición %s nacerá en %s@%s, una versión MINOR nueva desde %s: familia %s, con el rig %s.")\
  X(VARIANT_SLOT, "%s admite %s.")                                                                                \
  X(VARIANT_SLOT_REQUIRED, "%s admite %s; su reserva es %s.")                                                     \
  X(VARIANT_SLOT_EMPTY, "%s no admite ninguna pieza todavía.")

namespace AeCharacterLab::Strings {
#define AE_CHARACTERLAB_STRING_CONSTANT(name, text) inline constexpr const char *name = text;
  AE_CHARACTERLAB_STRINGS(AE_CHARACTERLAB_STRING_CONSTANT)
#undef AE_CHARACTERLAB_STRING_CONSTANT

  // Todos los textos, en el orden de la tabla: la prueba comprueba que las fuentes del editor los cubren.
#define AE_CHARACTERLAB_STRING_ENTRY(name, text) text,
  inline constexpr const char *const ALL[] = {AE_CHARACTERLAB_STRINGS(AE_CHARACTERLAB_STRING_ENTRY)};
#undef AE_CHARACTERLAB_STRING_ENTRY
} // namespace AeCharacterLab::Strings
