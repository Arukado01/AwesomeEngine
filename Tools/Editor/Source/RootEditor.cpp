#include "Editor/RootEditor.h"

#include "Editor/Document.h"
#include "Editor/RootActions.h"
#include "ProjectGenerator/Text.h"

#include <system_error>

namespace AeEditor {
  namespace {
    std::string Utf8(const std::filesystem::path &path) { return AeProject::Text::PathToUtf8(path); }
  } // namespace

  std::optional<RootEditorInfo> ReadRootEditorInfo(const std::filesystem::path &file, std::string &problem) {
    problem.clear();
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) {
      return std::nullopt; // sin archivo es el gestor de proyectos, no un error
    }
    Document document(file, ROOT_EDITOR_SCHEMA_VERSION);
    nlohmann::json data;
    const DocumentResult loaded = document.Load(data);
    if (!loaded) {
      problem = loaded.message;
      return std::nullopt;
    }
    const auto text = [&data](const char *field) -> std::string {
      const auto found = data.find(field);
      return found != data.end() && found->is_string() ? found->get<std::string>() : std::string();
    };
    RootEditorInfo info{AeProject::Text::PathFromUtf8(text("root")), text("project")};
    if (info.root.empty() || !info.root.is_absolute()) {
      problem = Utf8(file) + ": field 'root' must be the absolute path of the project root";
      return std::nullopt;
    }
    if (info.project.empty()) {
      problem = Utf8(file) + ": field 'project' must name the CMake project";
      return std::nullopt;
    }
    return info;
  }

  std::filesystem::path RootSessionFile(const std::filesystem::path &home, const std::filesystem::path &root) {
    return home / "sessions" / (RootFileStem(root) + ".json");
  }
} // namespace AeEditor
