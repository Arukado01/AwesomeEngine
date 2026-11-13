#include "Editor/RootStatus.h"

#include "Editor/ProjectStore.h"
#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Text.h"

#include <optional>
#include <sstream>
#include <string_view>
#include <system_error>

namespace AeEditor {
  namespace {
    // Valor de una entrada de CMakeCache.txt, que tiene la forma NOMBRE:TIPO=valor.
    std::optional<std::string> CacheValue(const std::string &cache, std::string_view name) {
      std::istringstream lines(cache);
      std::string line;
      while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') {
          line.pop_back();
        }
        if (line.size() > name.size() && line.compare(0, name.size(), name) == 0 && line[name.size()] == ':') {
          if (const std::size_t equals = line.find('=', name.size()); equals != std::string::npos) {
            return line.substr(equals + 1);
          }
        }
      }
      return std::nullopt;
    }

    std::string Utf8(const std::filesystem::path &path) { return AeProject::Text::PathToUtf8(path); }
  } // namespace

  std::filesystem::path BinaryDir(const std::filesystem::path &root) { return root / "Build"; }

  bool CanOpen(RootState state) { return state == RootState::Ready || state == RootState::NotBuilt; }

  RootReport InspectRoot(const AeProject::Catalog &catalog, const AeProject::Options &options, const std::filesystem::path &root,
                         const std::filesystem::path &engine) {
    RootReport report;
    report.binaryDir = BinaryDir(root);
    std::error_code error;
    if (!std::filesystem::is_directory(root, error)) {
      report.state = RootState::Missing;
      report.diagnostic = Utf8(root) + ": the folder does not exist";
      return report;
    }

    // Lo mismo que validate --all: esquema, IDs, colisiones, fuentes, assets, catálogos y resolución estricta.
    std::vector<AeProject::Problem> problems;
    AeProject::ProjectSet set;
    try {
      if (AeProject::DescriptorFiles(root).empty()) {
        problems.push_back({"Games/Projects", "", "no game descriptors: this folder is not a project root"});
      } else {
        set = AeProject::LoadProjects(catalog, root, options, AeProject::ResolveMode::Strict, problems);
      }
    } catch (const AeProject::Failure &failure) {
      problems.insert(problems.end(), failure.Problems().begin(), failure.Problems().end());
    } catch (const std::exception &cause) {
      problems.push_back({Utf8(root), "", cause.what()});
    }
    for (const AeProject::LoadedProject &project : set.projects) {
      report.games.push_back({project.descriptor.id, project.descriptor.menu.title, project.descriptor.menu.visible});
    }
    report.problems = static_cast<int>(problems.size());
    if (!problems.empty()) {
      report.state = RootState::Errors;
      report.diagnostic = AeProject::Format(problems.front());
      return report;
    }

    // Compilación: la caché de CMake dice contra qué motor se configuró y cómo se llama el ejecutable.
    std::optional<std::string> cache;
    try {
      cache = AeProject::Files::Read(report.binaryDir / "CMakeCache.txt");
    } catch (const std::exception &) {
      cache.reset();
    }
    if (!cache) {
      report.state = RootState::NotBuilt;
      report.diagnostic = "Build/CMakeCache.txt: not configured yet";
      return report;
    }
    const std::optional<std::string> engineDir = CacheValue(*cache, "AE_ENGINE_DIR");
    report.engineInCache = engineDir ? AeProject::Text::PathFromUtf8(*engineDir) : std::filesystem::path();
    if (!engineDir || engineDir->empty() || !SameRoot(report.engineInCache, engine)) {
      report.state = RootState::OtherEngine;
      report.diagnostic = "Build/CMakeCache.txt: AE_ENGINE_DIR is '" + engineDir.value_or("") + "', not this engine (" + Utf8(engine) + ")";
      return report;
    }
    const std::optional<std::string> name = CacheValue(*cache, "CMAKE_PROJECT_NAME");
#ifdef _WIN32
    const std::string suffix = ".exe";
#else
    const std::string suffix;
#endif
    if (name && !name->empty()) {
      report.executable = report.binaryDir / AeProject::Text::PathFromUtf8(*name + suffix);
    }
    if (report.executable.empty() || !std::filesystem::is_regular_file(report.executable, error)) {
      report.state = RootState::NotBuilt;
      report.diagnostic = "Build/" + (name ? *name + suffix : std::string("<project>")) + ": not built yet";
      return report;
    }
    report.state = RootState::Ready;
    return report;
  }
} // namespace AeEditor
