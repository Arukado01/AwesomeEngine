#include "Editor/EditorApp.h"
#include "Editor/Panels/ConsolePanel.h"
#include "Editor/Panels/PreferencesPanel.h"

namespace AeEditor {
  // Registro explícito, ningún panel se registra solo.
  void AddBuiltinPanels(EditorApp &app) {
    app.AddPanel(std::make_unique<ConsolePanel>(app.Console()));
    app.AddPanel(std::make_unique<PreferencesPanel>(app.PreferencesState(), app.Home()));
  }
} // namespace AeEditor
