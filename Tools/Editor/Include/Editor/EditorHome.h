#pragma once

#include <filesystem>
#include <functional>
#include <optional>

namespace AeEditor {
  // Lee una variable de entorno; vacío si no existe. Es un parámetro para probar la regla sin tocar el entorno real.
  using EnvironmentReader = std::function<std::optional<std::filesystem::path>(const char *name)>;

  // Carpeta de usuario del editor (Docs 12 §12): preferencias, distribuciones y, más adelante, la lista de proyectos.
  // AE_EDITOR_HOME la sustituye; si no, %APPDATA%/AwesomeEngine/Editor en Windows y la carpeta de configuración en los demás.
  // Vacía si el entorno no dice dónde: el editor arranca, pero no guarda nada.
  std::filesystem::path ResolveEditorHome(const EnvironmentReader &environment);
  std::filesystem::path ResolveEditorHome(); // con el entorno del proceso
} // namespace AeEditor
