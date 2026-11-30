#pragma once

#include <filesystem>
#include <functional>
#include <optional>

namespace AeEditor {
  // Lee el entorno, inyectable para probar sin tocar el real.
  using EnvironmentReader = std::function<std::optional<std::filesystem::path>(const char *name)>;

  // Carpeta del editor, AE_EDITOR_HOME o la del sistema.
  std::filesystem::path ResolveEditorHome(const EnvironmentReader &environment);
  std::filesystem::path ResolveEditorHome(); // con el entorno del proceso
} // namespace AeEditor
