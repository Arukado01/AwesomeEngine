#include "Editor/EditorApp.h"
#include "Editor/Panels/BuildPanel.h"
#include "Editor/Panels/CatalogPanel.h"
#include "Editor/Panels/ConsolePanel.h"
#include "Editor/Panels/GamePanel.h"
#include "Editor/Panels/PreferencesPanel.h"
#include "Editor/Panels/ProjectSettingsPanel.h"
#include "Editor/Panels/RootPanels.h"
#include "Editor/Panels/SystemPanels.h"

namespace AeEditor {
  // Registro explícito, ningún panel se registra solo.
  void AddBuiltinPanels(EditorApp &app) {
    app.AddPanel(std::make_unique<ConsolePanel>(app.Console()));
    app.AddPanel(std::make_unique<PreferencesPanel>(app.PreferencesState(), app.Home()));
    app.AddPanel(std::make_unique<CatalogPanel>(app.Engine()));
    app.AddPanel(std::make_unique<ExplorerPanel>(app)); // los tres de la raíz piden una raíz abierta
    app.AddPanel(std::make_unique<ContentPanel>(app));
    app.AddPanel(std::make_unique<DetailsPanel>(app));
    app.AddPanel(std::make_unique<BuildPanel>(app)); // Compilación, solo con una raíz abierta
    app.AddPanel(std::make_unique<ProjectSettingsPanel>(app)); // Ajustes del proyecto, con juego o sin él
    if (app.HostsGame()) {
      app.AddPanel(std::make_unique<GamePanel>(app)); // Vista de juego, solo en el editor de una raíz
      AddSystemPanels(app); // sistemas del motor en vivo, piden el juego
    }
  }
} // namespace AeEditor
