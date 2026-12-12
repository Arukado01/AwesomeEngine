#pragma once

#include <memory>

namespace AeEditor {
  class EditorApp;
}

// CharacterLab en el editor: el runner llama a AddPanels en AwesomeEditor y en el editor de cada raíz.
namespace AeCharacterLab {
  class Workbench;

  inline constexpr const char *CHARACTERS_PANEL = "characterlab.characters"; // proyecto, catálogo y dibujos
  inline constexpr const char *CANVAS_PANEL = "characterlab.canvas"; // el dibujo abierto, con deshacer y rehacer
  inline constexpr const char *LAYERS_PANEL = "characterlab.layers"; // sus capas
  inline constexpr const char *COLORS_PANEL = "characterlab.colors"; // colores y paletas del proyecto
  inline constexpr const char *IMPORT_PANEL = "characterlab.import"; // la mesa de importación y preparación
  inline constexpr const char *PREVIEW_PANEL = "characterlab.preview"; // la pieza preparada con el compositor del motor
  inline constexpr const char *APPEARANCE_PANEL = "characterlab.appearance"; // ensamblar un personaje con las piezas del catálogo
  inline constexpr const char *PART_PANEL = "characterlab.part"; // la ficha de una pieza publicada
  inline constexpr const char *RIG_PANEL = "characterlab.rig"; // el editor de rigs
  inline constexpr const char *LIBRARY_PANEL = "characterlab.library"; // la biblioteca de recursos

  // Registra los paneles antes de que arranque el editor y devuelve la sesión que comparten (las pruebas la consultan).
  std::shared_ptr<Workbench> AddPanels(AeEditor::EditorApp &app);
} // namespace AeCharacterLab
