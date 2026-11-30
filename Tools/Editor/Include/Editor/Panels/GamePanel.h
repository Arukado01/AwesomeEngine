#pragma once

#include "Editor/EditorPanel.h"

namespace AeEditor {
  class EditorApp;
  class UiProbe;

  inline constexpr const char *GAME_PANEL = "game"; // identidad estable del panel «Vista de juego» en las distribuciones

  // Panel «Vista de juego» (4C.7, Docs 12 §6 y §10): el juego de la raíz dentro de su editor, a tamaño real.
  class GamePanel final : public EditorPanel {
  private:
    EditorApp &app_;

  public:
    explicit GamePanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Dibuja el juego en el hueco libre de la ventana en curso y le dice al marco dónde quedó; también para la vista maximizada.
  void DrawGameView(EditorApp &app, UiProbe &probe);
} // namespace AeEditor
