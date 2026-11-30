#include "ProjectGenerator/Project.h"

#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Sha256.h"
#include "ProjectGenerator/Templates.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <map>

namespace AeProject {
  namespace {
    constexpr std::string_view SEPARATOR("\0", 1); // separa campos en las huellas para que no se confundan

    // Un asset debe existir con esa capitalización exacta y no salir de Content/ por un enlace.
    void CheckAsset(const std::filesystem::path &root, const std::string &asset, const std::string &file,
                    const std::string &field, std::vector<Problem> &problems) {
      if (!Files::ExistsExactCase(root, "Content/" + asset)) {
        problems.push_back({file, field, "'" + asset + "' does not exist under Content/ with that exact capitalization"});
        return;
      }
      std::error_code ec;
      const auto content = std::filesystem::weakly_canonical(root / "Content", ec);
      const auto target = std::filesystem::weakly_canonical(root / "Content" / Text::PathFromUtf8(asset), ec);
      const auto relative = target.lexically_relative(content);
      if (ec || relative.empty() || *relative.begin() == "..") {
        problems.push_back({file, field, "'" + asset + "' leaves Content/ through a link"});
      }
    }

    void CheckSources(const std::filesystem::path &root, const Descriptor &descriptor, std::vector<Problem> &problems) {
      const SourcePaths paths = PathsFor(descriptor.id);
      for (const std::string &source : {paths.config, paths.types, paths.header, paths.source}) {
        if (!Files::ExistsExactCase(root, source)) {
          problems.push_back({descriptor.file, "id", "needs " + source + ", which does not exist with that exact name"});
        }
      }
      for (std::size_t i = 0; i < descriptor.parts.size(); ++i) {
        if (!Text::IsIdentifier(descriptor.parts[i])) {
          continue; // el nombre inválido ya está informado
        }
        const auto [header, source] = PartPaths(descriptor.id, descriptor.parts[i]);
        for (const std::string &path : {header, source}) {
          if (!Files::ExistsExactCase(root, path)) {
            problems.push_back({descriptor.file, "parts[" + std::to_string(i) + "]", "needs " + path + ", which does not exist with that exact name"});
          }
        }
      }
    }

    // Regla genérica de characterCatalog (05 §4): no activa módulos, exige character-2d publicada y resuelta.
    void CheckCharacterCatalog(const Catalog &catalog, const Descriptor &descriptor, const Resolution &resolution,
                               bool resolved, std::vector<Problem> &problems) {
      const Module *characters = catalog.FindModule("character-2d");
      if (!characters) {
        problems.push_back({descriptor.file, "characterCatalog", "needs the capability 'character-2d', which this catalog does not define"});
      } else if (!characters->available) {
        problems.push_back({descriptor.file, "characterCatalog",
                            "needs the capability 'character-2d', which is planned for phase " + characters->phase +
                                "; the catalog reference cannot be published yet"});
      } else if (resolved && !resolution.Contains("character-2d")) {
        problems.push_back({descriptor.file, "characterCatalog",
                            "needs 'character-2d' in the resolved set; add it to enable (characterCatalog does not enable modules)"});
      }
    }
  } // namespace

  std::filesystem::path ProjectsFolder(const std::filesystem::path &root) { return root / "Games" / "Projects"; }

  std::filesystem::path AuthoringLockPath(const std::filesystem::path &root) { return ProjectsFolder(root) / ".ae-authoring.lock"; }

  std::vector<std::filesystem::path> DescriptorFiles(const std::filesystem::path &root) {
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(ProjectsFolder(root), ec), end; !ec && it != end; it.increment(ec)) {
      const std::string name = Text::PathToUtf8(it->path().filename());
      // El bloqueo, el diario y la preparación empiezan por '.': no son descriptores.
      if (it->is_regular_file() && name.ends_with(".json") && !name.starts_with(".")) {
        files.push_back(it->path());
      }
    }
    std::ranges::sort(files, {}, [](const std::filesystem::path &path) { return Text::PathToUtf8(path.filename()); });
    return files;
  }

  ProjectSet LoadProjects(const Catalog &catalog, const std::filesystem::path &root, const Options &options,
                          ResolveMode mode, std::vector<Problem> &problems, const std::map<std::string, std::string> &replaced) {
    ProjectSet set;
    Sha256 fingerprint;
    fingerprint.Update(catalog.fingerprint);
    fingerprint.Update(SEPARATOR);
    fingerprint.Update(DescribeOptions(options));

    std::map<std::string, std::string> lowered; // ID en minúsculas -> descriptor que lo reclamó primero
    std::map<std::string, std::string> artCatalogs; // catalogId@versión -> manifiesto declarado
    std::map<int, std::string> positions; // menu.order -> descriptor visible que ya ocupa esa posición
    for (const auto &path : DescriptorFiles(root)) {
      const std::string file = "Games/Projects/" + Text::PathToUtf8(path.filename());
      const auto pending = replaced.find(file);
      const std::string bytes = pending != replaced.end() ? pending->second : Files::Read(path).value_or("");
      fingerprint.Update(SEPARATOR);
      fingerprint.Update(file);
      fingerprint.Update(SEPARATOR);
      fingerprint.Update(bytes);

      const std::size_t before = problems.size();
      auto descriptor = ParseDescriptor(bytes, file, problems);
      if (!descriptor) {
        continue;
      }
      ValidateDescriptor(*descriptor, catalog, problems);
      if (const auto [it, inserted] = lowered.emplace(Text::Lower(descriptor->id), file); !inserted) {
        problems.push_back({file, "id", "'" + descriptor->id + "' collides with " + it->second + " on case-insensitive file systems"});
      }
      // Dos botones en la misma posición harían el orden ambiguo; un proyecto oculto no ocupa posición.
      if (descriptor->menu.visible && descriptor->menu.order) {
        if (const auto [it, inserted] = positions.emplace(*descriptor->menu.order, file); !inserted) {
          problems.push_back({file, "menu.order", "position " + std::to_string(*descriptor->menu.order) + " is already used by " + it->second});
        }
      }

      const std::size_t beforeResolve = problems.size();
      Resolution resolution = Resolve(*descriptor, catalog, options, mode, problems);
      const bool resolved = problems.size() == beforeResolve;
      if (Text::IsIdentifier(descriptor->id)) {
        CheckSources(root, *descriptor, problems);
      }
      for (std::size_t i = 0; i < descriptor->assets.size(); ++i) {
        if (Text::RelativePathProblem(descriptor->assets[i]).empty()) {
          CheckAsset(root, descriptor->assets[i], file, "assets[" + std::to_string(i) + "]", problems);
        }
      }
      if (const auto &reference = descriptor->characterCatalog) {
        CheckCharacterCatalog(catalog, *descriptor, resolution, resolved, problems);
        const std::string identity = reference->catalogId + "@" + reference->catalogVersion;
        if (const auto [it, inserted] = artCatalogs.emplace(identity, reference->manifest);
            !inserted && it->second != reference->manifest) {
          problems.push_back({file, "characterCatalog", "declares " + identity + " with manifest '" + reference->manifest +
                                                            "' but another project uses '" + it->second + "' for the same identity"});
        }
      }
      if (problems.size() == before) {
        set.projects.push_back({std::move(*descriptor), std::move(resolution), Sha256Hex(bytes)});
      }
    }
    set.fingerprint = fingerprint.HexDigest();
    return set;
  }
} // namespace AeProject
