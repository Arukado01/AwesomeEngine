#include "Editor/Panels/GamePanel.h"

#include "Editor/EditorApp.h"
#include "Editor/GameView.h"
#include "Editor/Strings.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"

#include <imgui-SFML.h>

#include <algorithm>
#include <cmath>

namespace AeEditor {
  const PanelInfo &GamePanel::Info() const {
    // En el centro, en los dos espacios de trabajo y solo con la raíz abierta, que en su editor lo está siempre.
    static const PanelInfo info{GAME_PANEL, Strings::PANEL_GAME, DockSlot::Center, EVERY_WORKSPACE, ImVec2(320.f, 240.f), true, true};
    return info;
  }

  void GamePanel::Draw(PanelContext &context) {
    if (app_.ViewMaximized()) {
      return; // la vista maximizada la dibuja el marco encima del área de acoplamiento; el panel sigue en su sitio
    }
    DrawGameView(app_, context.probe);
  }

  void DrawGameView(EditorApp &app, UiProbe &probe) {
    GameView *game = app.Game();
    if (game == nullptr) {
      ImGui::Indent(ImGui::GetStyle().WindowPadding.x); // el panel no tiene márgenes: el aviso no va pegado al borde
      Widgets::Hint(Strings::GAME_NOT_STARTED);
      ImGui::Unindent(ImGui::GetStyle().WindowPadding.x);
      return;
    }
    const ImVec2 min = ImGui::GetCursorScreenPos();
    const ImVec2 available = ImGui::GetContentRegionAvail();
    // Píxeles enteros: la textura del motor mide lo mismo que este hueco y se ve 1:1, sin estirarse.
    const ImVec2 size(std::max(1.f, std::floor(available.x)), std::max(1.f, std::floor(available.y)));
    const sf::RenderTexture &texture = game->Texture();
    if (const sf::Vector2u made = texture.getSize(); made.x > 0 && made.y > 0) {
      ImGui::Image(texture, sf::Vector2f(made)); // si el hueco acaba de cambiar, la del frame anterior: un frame, recortada y nunca estirada
      ImGui::SetCursorScreenPos(min);
    }
    // Un botón invisible encima: un clic en la imagen no arrastra el panel y Dear ImGui dice si algo la tapa.
    ImGui::InvisibleButton("##game-view", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    probe.MarkLastItem("game.view");
    app.ReportViewArea(*ImGui::GetWindowViewport(), min, size, ImGui::IsItemHovered());
  }
} // namespace AeEditor
