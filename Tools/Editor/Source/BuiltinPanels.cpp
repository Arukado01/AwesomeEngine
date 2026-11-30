#include "Editor/EditorApp.h"
#include "Editor/Panels/CatalogPanel.h"
#include "Editor/Panels/ConsolePanel.h"
#include "Editor/Panels/PreferencesPanel.h"

namespace AeEditor {
  // Registro explícito (Docs 12 §6): ningún panel se registra solo al cargarse su unidad de traducción.
  void AddBuiltinPanels(EditorApp &app) {
    app.AddPanel(std::make_unique<ConsolePanel>(app.Console()));
    app.AddPanel(std::make_unique<PreferencesPanel>(app.PreferencesState(), app.Home()));
    app.AddPanel(std::make_unique<CatalogPanel>(app.Engine()));
  }
} // namespace AeEditor
