#include "Editor/EditorHome.h"

#include "Platform.h"

#include <system_error>

namespace AeEditor {
  namespace {
    // Una variable definida pero vacía cuenta como ausente.
    std::optional<std::filesystem::path> Value(const EnvironmentReader &environment, const char *name) {
      std::optional<std::filesystem::path> value = environment(name);
      if (value && value->empty()) {
        value.reset();
      }
      return value;
    }

    // Absoluta y sin "." ni "..": la carpeta no debe cambiar si después cambia el directorio de trabajo.
    std::filesystem::path Normalized(const std::filesystem::path &path) {
      std::error_code ec;
      const std::filesystem::path absolute = std::filesystem::absolute(path, ec);
      return (ec ? path : absolute).lexically_normal();
    }
  } // namespace

  std::filesystem::path ResolveEditorHome(const EnvironmentReader &environment) {
    if (const auto chosen = Value(environment, "AE_EDITOR_HOME")) {
      return Normalized(*chosen);
    }
#ifdef _WIN32
    if (const auto roaming = Value(environment, "APPDATA")) {
      return Normalized(*roaming / "AwesomeEngine" / "Editor");
    }
#else
    if (const auto config = Value(environment, "XDG_CONFIG_HOME")) {
      return Normalized(*config / "AwesomeEngine" / "Editor");
    }
    if (const auto home = Value(environment, "HOME")) {
      return Normalized(*home / ".config" / "AwesomeEngine" / "Editor");
    }
#endif
    return {};
  }

  std::filesystem::path ResolveEditorHome() { return ResolveEditorHome(Platform::Environment); }
} // namespace AeEditor
