#pragma once

#include "Editor/EditorPanel.h"

namespace AeEditor {
  class EditorApp;
  class UiProbe;

  inline constexpr const char *GAME_PANEL = "game"; // identidad estable del panel «Vista de juego» en las distribuciones

  // Panel «Vista de juego» con el juego a tamaño real.
  class GamePanel final : public EditorPanel {
  private:
    EditorApp &app_;

  public:
    explicit GamePanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Dibuja el juego en el hueco libre y avisa dónde.
  void DrawGameView(EditorApp &app, UiProbe &probe);
} // namespace AeEditor
