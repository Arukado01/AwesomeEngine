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
  // Registro explícito (Docs 12 §6): ningún panel se registra solo al cargarse su unidad de traducción.
  void AddBuiltinPanels(EditorApp &app) {
    app.AddPanel(std::make_unique<ConsolePanel>(app.Console()));
    app.AddPanel(std::make_unique<PreferencesPanel>(app.PreferencesState(), app.Home()));
    app.AddPanel(std::make_unique<CatalogPanel>(app.Engine()));
    app.AddPanel(std::make_unique<ExplorerPanel>(app)); // los tres de la raíz solo se abren con una raíz abierta
    app.AddPanel(std::make_unique<ContentPanel>(app));
    app.AddPanel(std::make_unique<DetailsPanel>(app));
    app.AddPanel(std::make_unique<BuildPanel>(app)); // Compilación (4C.4): también solo con una raíz abierta
    app.AddPanel(std::make_unique<ProjectSettingsPanel>(app)); // Ajustes del proyecto (4C.8): el archivo, con juego o sin él
    if (app.HostsGame()) {
      app.AddPanel(std::make_unique<GamePanel>(app)); // Vista de juego (4C.7): solo en el editor de una raíz
      AddSystemPanels(app); // los sistemas del motor en vivo (4C.8): necesitan el juego
    }
  }
} // namespace AeEditor
