#include "Editor/EditorApp.h"
#include "Editor/EditorHome.h"

#include <SFML/GpuPreference.hpp>

#include <cstdio>
#include <exception>
#include <utility>

// Como el runner del motor: con dos tarjetas gráficas se pide la dedicada.
SFML_DEFINE_DISCRETE_GPU_PREFERENCE

int main() {
  try {
    AeEditor::EditorOptions options;
    options.home = AeEditor::ResolveEditorHome();
    options.showProjects = true; // se abre con el gestor de proyectos, en su propia ventana (Docs 12 §8)
    AeEditor::EditorApp app(std::move(options));
    AeEditor::AddBuiltinPanels(app);
    return app.Run();
  } catch (const std::exception &cause) {
    std::fprintf(stderr, "AwesomeEditor: %s\n", cause.what()); // sin ventana ni consola propia donde decirlo
    return 1;
  }
}
