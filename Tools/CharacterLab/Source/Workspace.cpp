#include "CharacterLab/Workspace.h"
#include "Panels.h"

#include "Editor/ConsoleLog.h"
#include "Editor/EditorApp.h"

#include <imgui.h>

namespace AeCharacterLab {
  Lab::~Lab() { Settle(); }

  void Lab::Settle() {
    if (DrawingDocument *document = bench_->Document()) {
      if (painter_.Pressed()) {
        painter_.Cancel(*document); // un trazo a medias no se guarda
      }
      (void)painter_.Commit(*document);
    }
  }

  Workbench &Lab::Update() {
    const int frame = ImGui::GetFrameCount();
    if (frame != frame_) {
      // Al entrar en Personajes, o al volver de otro espacio, quedan delante Personajes, Lienzo y Capas, no Colores, Importación y
      // Vista previa, que comparten zona con ellos. También en el frame siguiente: el panel que aparece se lleva el foco y su pestaña.
      const bool inWorkspace = app_.CurrentWorkspace() == AeEditor::Workspace::Characters;
      if (inWorkspace && (!inWorkspace_ || frame_ < 0 || frame - frame_ > 1)) {
        front_ = 2;
      }
      if (!inWorkspace) {
        front_ = 0;
      } else if (front_ > 0) {
        --front_;
        app_.ShowPanel(CHARACTERS_PANEL);
        app_.ShowPanel(CANVAS_PANEL);
        app_.ShowPanel(LAYERS_PANEL);
      }
      inWorkspace_ = inWorkspace;
      frame_ = frame;
      AeEditor::ProjectView &view = app_.View();
      if (view.Root() != bench_->Root()) {
        Settle(); // otra raíz: lo que flota entra en el dibujo antes de que la sesión lo guarde y lo cierre
      }
      bench_->Sync(view.Root(), view.Games(), view.Revision());
      if (bench_->DocumentSerial() != documentSerial_) {
        documentSerial_ = bench_->DocumentSerial();
        painter_.Forget(); // otro dibujo: sin la selección ni el flotante del anterior
      }
      bench_->Tick(ImGui::GetTime());
    }
    return *bench_;
  }

  void HistoryShortcuts(DrawingDocument &document, Painter &painter) {
    if (ImGui::GetIO().WantTextInput) {
      return; // escribiendo en un campo, Ctrl+Z es del campo
    }
    // Con la ruta por defecto, el atajo solo llega al panel que tiene el foco: nunca al juego ni a otro panel.
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z)) {
      if (painter.Busy()) {
        painter.Cancel(document); // primero se deshace lo que está a medias: un flotante vuelve a su sitio
      } else {
        document.Undo();
      }
    }
    if ((ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z)) && !painter.Busy()) {
      document.Redo();
    }
  }

  void EditShortcuts(DrawingDocument &document, Painter &painter) {
    if (ImGui::GetIO().WantTextInput) {
      return; // una letra escrita en un campo no cambia de herramienta
    }
    static constexpr std::pair<ImGuiKey, Tool> TOOLS[] = {{ImGuiKey_B, Tool::Pencil},         {ImGuiKey_E, Tool::Eraser},     {ImGuiKey_G, Tool::Fill},
                                                          {ImGuiKey_L, Tool::Line},           {ImGuiKey_U, Tool::Rectangle},  {ImGuiKey_O, Tool::Ellipse},
                                                          {ImGuiKey_I, Tool::Picker},         {ImGuiKey_M, Tool::SelectRectangle}, {ImGuiKey_Q, Tool::SelectLasso},
                                                          {ImGuiKey_V, Tool::Move}};
    for (const auto &[key, tool] : TOOLS) {
      if (ImGui::Shortcut(key)) {
        painter.Use(tool, &document);
      }
    }
    if (ImGui::Shortcut(ImGuiKey_X)) {
      painter.SwapColors();
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_A)) {
      (void)painter.SelectAll(document);
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_C)) {
      (void)painter.Copy(document);
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_X)) {
      (void)painter.Cut(document);
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_V)) {
      (void)painter.Paste(document);
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_D)) {
      (void)painter.Duplicate(document);
    }
    if (ImGui::Shortcut(ImGuiKey_Delete)) {
      (void)painter.Delete(document);
    }
    if (ImGui::Shortcut(ImGuiKey_Enter) || ImGui::Shortcut(ImGuiKey_KeypadEnter)) {
      (void)painter.Commit(document);
    }
    if (ImGui::Shortcut(ImGuiKey_Escape)) {
      if (painter.Busy()) {
        painter.Cancel(document);
      } else {
        painter.Deselect(document);
      }
    }
  }

  std::shared_ptr<Workbench> AddPanels(AeEditor::EditorApp &app) {
    AeEditor::ConsoleLog &console = app.Console();
    // Lo que pasa con catálogos, dibujos y paletas se anota en la Consola del editor, en inglés como el resto del registro.
    auto bench = std::make_shared<Workbench>([&console](bool error, const std::string &text) {
      console.Add(error ? AeEditor::LogLevel::Error : AeEditor::LogLevel::Info, text);
    });
    auto lab = std::make_shared<Lab>(app, bench);
    app.AddPanel(std::make_unique<CharactersPanel>(lab));
    app.AddPanel(std::make_unique<CanvasPanel>(lab));
    app.AddPanel(std::make_unique<LayersPanel>(lab));
    app.AddPanel(std::make_unique<ColorsPanel>(lab));
    app.AddPanel(std::make_unique<ImportPanel>(lab));
    app.AddPanel(std::make_unique<PreviewPanel>(lab));
    app.AddPanel(std::make_unique<AppearancePanel>(lab));
    app.AddPanel(std::make_unique<PartPanel>(lab));
    app.AddPanel(std::make_unique<RigPanel>(lab));
    app.AddPanel(std::make_unique<LibraryPanel>(lab));
    return bench;
  }
} // namespace AeCharacterLab
