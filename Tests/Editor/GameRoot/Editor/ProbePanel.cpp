// Panel que el proyecto Probe aporta a su editor (R31): lo que ha recibido la escena, con la API pública del editor.
#include "Editor/EditorApp.h"
#include "Editor/EditorPanel.h"
#include "Editor/UiProbe.h"
#include "Probe.h"

#include <imgui.h>

#include <memory>

namespace {
  class CountersPanel final : public AeEditor::EditorPanel {
  public:
    const AeEditor::PanelInfo &Info() const override {
      // A la derecha y solo con la raíz abierta, como los paneles de raíz del editor.
      static const AeEditor::PanelInfo info{"probe.counters", "Contadores de Probe", AeEditor::DockSlot::Right, AeEditor::EVERY_WORKSPACE,
                                            ImVec2(200.f, 120.f), true};
      return info;
    }

    void Draw(AeEditor::PanelContext &context) override {
      ImGui::Text("Update: %d", Probe::counters.updates);
      context.probe.MarkLastItem("probe.counters.updates");
      ImGui::Text("Teclas: %d  Clics: %d", Probe::counters.keys, Probe::counters.clicks);
    }
  };
} // namespace

// La que nombra EDITOR_REGISTER en el CMakeLists de la raíz: el editor la llama al arrancar, antes de abrir la raíz.
void RegisterProbePanels(AeEditor::EditorApp &app) { app.AddPanel(std::make_unique<CountersPanel>()); }
