#include "Editor/EditorApp.h"
#include "Editor/EditorHome.h"

#include <SFML/GpuPreference.hpp>

#include <cstdio>
#include <exception>
#include <utility>

// Con dos tarjetas gráficas pide la dedicada, como el motor.
SFML_DEFINE_DISCRETE_GPU_PREFERENCE

int main() {
  try {
    AeEditor::EditorOptions options;
    options.home = AeEditor::ResolveEditorHome();
    options.showProjects = true; // abre con el gestor en su propia ventana
    AeEditor::EditorApp app(std::move(options));
    AeEditor::AddBuiltinPanels(app);
    return app.Run();
  } catch (const std::exception &cause) {
    std::fprintf(stderr, "AwesomeEditor: %s\n", cause.what()); // sin ventana ni consola propia donde decirlo
    return 1;
  }
}
