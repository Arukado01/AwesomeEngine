#include "CharacterLab/Workspace.h"
#include "Panels.h"

#include "Editor/ConsoleLog.h"
#include "Editor/EditorApp.h"

#include <imgui.h>

namespace AeCharacterLab {
  Workbench &Lab::Update() {
    if (ImGui::GetFrameCount() != frame_) {
      frame_ = ImGui::GetFrameCount();
      AeEditor::ProjectView &view = app_.View();
      bench_->Sync(view.Root(), view.Games(), view.Revision());
      bench_->Tick(ImGui::GetTime());
    }
    return *bench_;
  }

  void HistoryShortcuts(DrawingDocument &document) {
    // Con la ruta por defecto, el atajo solo llega al panel que tiene el foco: nunca al juego ni a otro panel.
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z)) {
      document.Undo();
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z)) {
      document.Redo();
    }
  }

  std::shared_ptr<Workbench> AddPanels(AeEditor::EditorApp &app) {
    AeEditor::ConsoleLog &console = app.Console();
    // Lo que pasa con catálogos y dibujos se anota en la Consola del editor, en inglés como el resto del registro.
    auto bench = std::make_shared<Workbench>([&console](bool error, const std::string &text) {
      console.Add(error ? AeEditor::LogLevel::Error : AeEditor::LogLevel::Info, text);
    });
    auto lab = std::make_shared<Lab>(app, bench);
    app.AddPanel(std::make_unique<CharactersPanel>(lab));
    app.AddPanel(std::make_unique<CanvasPanel>(lab));
    app.AddPanel(std::make_unique<LayersPanel>(lab));
    return bench;
  }
} // namespace AeCharacterLab
