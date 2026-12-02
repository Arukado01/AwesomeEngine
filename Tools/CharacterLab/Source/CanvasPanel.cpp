#include "CharacterLab/Strings.h"
#include "CharacterLab/Workspace.h"
#include "Panels.h"

#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"

#include <imgui-SFML.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace AeCharacterLab {
  namespace {
    constexpr int MAX_ZOOM = 32; // múltiplos enteros 1×–32× (Docs 04 §9.1)
    constexpr float CHECKER = 8.f; // lado de los cuadros del fondo transparente, en píxeles de pantalla

    // Fondo a cuadros bajo el dibujo: lo transparente se distingue del blanco y del negro.
    void Checkerboard(ImDrawList &draw, ImVec2 min, ImVec2 max) {
      const ImU32 light = IM_COL32(204, 204, 204, 255);
      const ImU32 dark = IM_COL32(153, 153, 153, 255);
      draw.AddRectFilled(min, max, light);
      int row = 0;
      for (float y = min.y; y < max.y; y += CHECKER, ++row) {
        int column = 0;
        for (float x = min.x; x < max.x; x += CHECKER, ++column) {
          if ((row + column) % 2 == 1) {
            draw.AddRectFilled(ImVec2(x, y), ImVec2(std::min(x + CHECKER, max.x), std::min(y + CHECKER, max.y)), dark);
          }
        }
      }
    }
  } // namespace

  const AeEditor::PanelInfo &CanvasPanel::Info() const {
    static const AeEditor::PanelInfo info{CANVAS_PANEL, Strings::PANEL_CANVAS, AeEditor::DockSlot::Center,
                                          AeEditor::WorkspaceBit(AeEditor::Workspace::Characters), ImVec2(320.f, 240.f)};
    return info;
  }

  void CanvasPanel::Draw(AeEditor::PanelContext &context) {
    Workbench &bench = lab_->Update();
    DrawingDocument *document = bench.Document();
    if (document == nullptr) {
      shownSerial_.reset();
      AeEditor::Widgets::Hint(Strings::NO_DRAWING);
      return;
    }
    HistoryShortcuts(*document);

    // Deshacer y rehacer, con el nombre del paso en la ayuda emergente.
    ImGui::BeginDisabled(!document->CanUndo());
    if (ImGui::Button(Strings::UNDO)) {
      document->Undo();
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.undo");
    if (document->CanUndo() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      ImGui::SetTooltip(Strings::UNDO_STEP, document->UndoLabel().c_str());
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!document->CanRedo());
    if (ImGui::Button(Strings::REDO)) {
      document->Redo();
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.redo");
    if (document->CanRedo() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      ImGui::SetTooltip(Strings::REDO_STEP, document->RedoLabel().c_str());
    }

    // Zoom entero que cabe en el panel; el manual llega con las herramientas de dibujo.
    const int width = document->Width();
    const int height = document->Height();
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const float line = ImGui::GetFrameHeightWithSpacing();
    const int fit = std::min(static_cast<int>(room.x) / width, static_cast<int>(room.y - line) / height);
    const int zoom = std::clamp(fit, 1, MAX_ZOOM);
    ImGui::SameLine();
    ImGui::TextDisabled(Strings::ZOOM, zoom);

    // La textura solo se rehace cuando cambia el dibujo: abrir otro, pintar, deshacer o tocar una capa.
    const sf::Vector2u size(static_cast<unsigned>(width), static_cast<unsigned>(height));
    if (shownSerial_ != bench.DocumentSerial() || shownRevision_ != document->Revision() || texture_.getSize() != size) {
      if (texture_.getSize() != size && !texture_.resize(size)) {
        AeEditor::Widgets::Error("CharacterLab could not create the canvas texture");
        return;
      }
      const Bitmap composite = document->Composite();
      texture_.update(composite.Bytes());
      shownSerial_ = bench.DocumentSerial();
      shownRevision_ = document->Revision();
    }

    // El dibujo centrado en lo que queda del panel, en píxeles enteros para que no se emborrone.
    const ImVec2 area = ImGui::GetContentRegionAvail();
    const ImVec2 shown(static_cast<float>(width * zoom), static_cast<float>(height * zoom));
    ImVec2 origin = ImGui::GetCursorScreenPos();
    origin.x = std::floor(origin.x + std::max(0.f, (area.x - shown.x) * 0.5f));
    origin.y = std::floor(origin.y + std::max(0.f, (area.y - shown.y) * 0.5f));
    Checkerboard(*ImGui::GetWindowDrawList(), origin, ImVec2(origin.x + shown.x, origin.y + shown.y));
    ImGui::SetCursorScreenPos(origin);
    ImGui::Image(texture_, sf::Vector2f(shown.x, shown.y));
    context.probe.MarkLastItem("characterlab.canvas.image");
  }
} // namespace AeCharacterLab
