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
    // Al centro, en ambos espacios, con la raíz abierta.
    static const PanelInfo info{GAME_PANEL, Strings::PANEL_GAME, DockSlot::Center, GAME_WORKSPACES, ImVec2(320.f, 240.f), true, true};
    return info;
  }

  void GamePanel::Draw(PanelContext &context) {
    if (app_.ViewMaximized()) {
      return; // maximizada la dibuja el marco, el panel sigue
    }
    DrawGameView(app_, context.probe);
  }

  void DrawGameView(EditorApp &app, UiProbe &probe) {
    GameView *game = app.Game();
    if (game == nullptr) {
      ImGui::Indent(ImGui::GetStyle().WindowPadding.x); // sangría para que el aviso no toque el borde
      Widgets::Hint(Strings::GAME_NOT_STARTED);
      ImGui::Unindent(ImGui::GetStyle().WindowPadding.x);
      return;
    }
    const ImVec2 min = ImGui::GetCursorScreenPos();
    const ImVec2 available = ImGui::GetContentRegionAvail();
    // Píxeles enteros para ver la textura 1:1, sin estirar.
    const ImVec2 size(std::max(1.f, std::floor(available.x)), std::max(1.f, std::floor(available.y)));
    const sf::RenderTexture &texture = game->Texture();
    if (const sf::Vector2u made = texture.getSize(); made.x > 0 && made.y > 0) {
      ImGui::Image(texture, sf::Vector2f(made)); // si cambió el hueco, la anterior recortada sin estirar
      ImGui::SetCursorScreenPos(min);
    }
    // Botón invisible para no arrastrar el panel al hacer clic.
    ImGui::InvisibleButton("##game-view", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    probe.MarkLastItem("game.view");
    app.ReportViewArea(*ImGui::GetWindowViewport(), min, size, ImGui::IsItemHovered());
  }
} // namespace AeEditor
