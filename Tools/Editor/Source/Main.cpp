#include "CharacterLab/Workspace.h"
#include "Editor/EditorApp.h"
#include "Editor/EditorHome.h"
#include "Editor/Panels/LevelPanels.h"
#include "Editor/ProjectPanels.h"
#include "Editor/RootEditor.h"
#include "Platform.h"

#include <SFML/GpuPreference.hpp>

#include <cstdio>
#include <exception>
#include <string>
#include <utility>

// Como el runner del motor: con dos tarjetas gráficas se pide la dedicada.
SFML_DEFINE_DISCRETE_GPU_PREFERENCE

int main(int argc, char **argv) {
  try {
    AeEditor::EditorOptions options;
    options.home = AeEditor::ResolveEditorHome();
    // Junto a <proyecto>_editor está la raíz que abre; sin ese archivo, este ejecutable es AwesomeEditor.
    std::string problem;
    const auto project = AeEditor::ReadRootEditorInfo(AeEditor::Platform::ExecutableDirectory() / AeEditor::ROOT_EDITOR_FILE, problem);
    if (!problem.empty()) {
      std::fprintf(stderr, "AwesomeEditor: %s\n", problem.c_str()); // sin su raíz este editor no sabe qué abrir
      return 1;
    }
    if (project) {
      options.root = project->root;
      options.project = project->project;
      options.game = AeEditor::MakeEngineGameView; // el motor con las escenas de la raíz, enlazadas en este ejecutable
      options.manager = AeEditor::ManagerFromArguments(argc, argv); // lo lanzó un gestor: «Compilar y reabrir» pasa por él
    } else {
      options.showProjects = true; // se abre con el gestor de proyectos, en su propia ventana
    }
    const bool root = !options.root.empty();
    AeEditor::EditorApp app(std::move(options));
    AeEditor::AddBuiltinPanels(app);
    (void)AeCharacterLab::AddPanels(app); // espacio de trabajo «Personajes», con raíz o sin ella
    if (root) {
      AeEditor::AddProjectPanels(app); // los que aporta el proyecto, registrados como los del editor antes de arrancar
      (void)AeEditor::AddLevelPanels(app); // espacio de trabajo «Niveles»: edita los niveles de los juegos con escena documental
    }
    return app.Run();
  } catch (const std::exception &cause) {
    std::fprintf(stderr, "AwesomeEditor: %s\n", cause.what()); // sin ventana ni consola propia donde decirlo
    return 1;
  }
}
