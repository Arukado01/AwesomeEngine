#include "CharacterLab/CatalogCopy.h"

#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <exception>
#include <optional>
#include <set>
#include <system_error>
#include <utility>

namespace AeCharacterLab {
  namespace {
    namespace fs = std::filesystem;

    constexpr std::string_view CHARACTERS = "Characters/";

    // Ruta de manifiesto que se puede seguir.
    bool Followable(std::string_view manifest) {
      if (!manifest.starts_with(CHARACTERS) || manifest.find_first_of("\\:") != std::string_view::npos) {
        return false;
      }
      std::size_t segments = 0;
      for (std::size_t start = 0; start <= manifest.size(); ++segments) {
        const std::size_t end = std::min(manifest.find('/', start), manifest.size());
        const std::string_view segment = manifest.substr(start, end - start);
        if (segment.empty() || segment == "." || segment == "..") {
          return false;
        }
        start = end + 1;
      }
      return segments >= 4; // Characters, dueño, versión y archivo
    }

    // Copia una carpeta de Content si no es enlace.
    void CopyFolder(const fs::path &root, std::string_view relative, const fs::path &content) {
      const fs::path from = root / "Content" / AeProject::Text::PathFromUtf8(relative);
      std::error_code error;
      if (fs::is_directory(from, error) && !AeProject::Files::IsLink(from)) {
        AeProject::Files::CopyTree(from, content / AeProject::Text::PathFromUtf8(relative));
      }
    }

    // Los manifiestos de una lista de importaciones ya leída.
    std::vector<std::string> Manifests(const nlohmann::json &imports) {
      std::vector<std::string> manifests;
      if (!imports.is_array()) {
        return manifests;
      }
      for (const nlohmann::json &item : imports) {
        if (item.is_object() && item.contains("manifest") && item["manifest"].is_string()) {
          manifests.push_back(item["manifest"].get<std::string>());
        }
      }
      return manifests;
    }

    // Lo que importa un manifiesto, o nada.
    std::vector<std::string> ImportsOf(const fs::path &root, const std::string &manifest) {
      try {
        const std::optional<std::string> bytes = AeProject::Files::Read(root / "Content" / AeProject::Text::PathFromUtf8(manifest));
        const nlohmann::json json = bytes ? nlohmann::json::parse(*bytes, nullptr, false) : nlohmann::json();
        return json.is_object() && json.contains("imports") ? Manifests(json["imports"]) : std::vector<std::string>{};
      } catch (const std::exception &) {
        return {};
      }
    }
  } // namespace

  void CopyCatalogs(const fs::path &root, const std::vector<std::string> &manifests, const fs::path &content) {
    std::vector<std::string> pending(manifests.rbegin(), manifests.rend());
    std::set<std::string> copied; // cada versión una vez
    while (!pending.empty()) {
      const std::string manifest = std::move(pending.back());
      pending.pop_back();
      if (!Followable(manifest)) {
        continue; // la carga dirá qué ruta no vale
      }
      const std::string folder = manifest.substr(0, manifest.rfind('/'));
      if (!copied.insert(folder).second) {
        continue;
      }
      CopyFolder(root, folder, content);
      CopyFolder(root, "Textures/" + folder.substr(CHARACTERS.size()), content); // sus páginas en Textures
      const std::vector<std::string> imported = ImportsOf(root, manifest);
      pending.insert(pending.end(), imported.rbegin(), imported.rend());
    }
  }

  std::vector<std::string> ImportedManifests(std::string_view imports) {
    return Manifests(nlohmann::json::parse(imports, nullptr, false));
  }
} // namespace AeCharacterLab
