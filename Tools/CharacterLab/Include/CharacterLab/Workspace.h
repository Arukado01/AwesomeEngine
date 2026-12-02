#pragma once

#include <memory>

namespace AeEditor {
  class EditorApp;
}

// CharacterLab se añade al editor con AddPanels.
namespace AeCharacterLab {
  class Workbench;

  inline constexpr const char *CHARACTERS_PANEL = "characterlab.characters"; // proyecto, catálogo y dibujos
  inline constexpr const char *CANVAS_PANEL = "characterlab.canvas"; // el dibujo abierto, con deshacer y rehacer
  inline constexpr const char *LAYERS_PANEL = "characterlab.layers"; // sus capas
  inline constexpr const char *COLORS_PANEL = "characterlab.colors"; // colores y paletas del proyecto

  // Registra los paneles y devuelve la sesión común.
  std::shared_ptr<Workbench> AddPanels(AeEditor::EditorApp &app);
} // namespace AeCharacterLab
