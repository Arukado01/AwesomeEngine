#include "CharacterLab/RigFile.h"
#include "CharacterLab/DrawingFile.h"

#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <cctype>
#include <exception>
#include <set>
#include <system_error>
#include <utility>

namespace AeCharacterLab {
  using OrderedJson = nlohmann::ordered_json;

  namespace {
    namespace fs = std::filesystem;

    std::string Lower(std::string_view text) {
      std::string lower(text);
      std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      return lower;
    }

    // Copia una carpeta entera sin seguir enlaces: el candidato nunca escribe a través de ellos en el catálogo activo.
    void CopyTree(const fs::path &from, const fs::path &to) {
      fs::create_directories(to);
      fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::skip_symlinks);
    }

    fs::path Under(const fs::path &base, const std::string &relative) { return base / AeProject::Text::PathFromUtf8(relative); }

    // La carpeta de la versión de un manifiesto, relativa a Content/: Characters/<dueño>/<versión>.
    std::string FolderOf(const std::string &manifest) {
      const std::size_t slash = manifest.rfind('/');
      return slash == std::string::npos ? std::string() : manifest.substr(0, slash);
    }

    // El archivo de una lista del manifiesto (rigs2d o rigTemplates) que declara ese ID, leído de la carpeta de la versión; vacío si ninguno.
    std::optional<std::pair<std::string, OrderedJson>> FindRecord(const fs::path &versionFolder, const OrderedJson &manifest, const char *list, const char *key,
                                                                  std::string_view id) {
      if (!manifest.contains(list) || !manifest[list].is_array()) {
        return std::nullopt;
      }
      for (const OrderedJson &entry : manifest[list]) {
        if (!entry.is_string()) {
          continue;
        }
        const std::optional<std::string> bytes = AeProject::Files::Read(Under(versionFolder, entry.get<std::string>()));
        OrderedJson json = bytes ? OrderedJson::parse(*bytes, nullptr, false) : OrderedJson();
        if (json.is_object() && json.contains(key) && json[key].is_string() && json[key].get<std::string>() == id) {
          return std::pair<std::string, OrderedJson>(entry.get<std::string>(), std::move(json));
        }
      }
      return std::nullopt;
    }

    std::optional<std::pair<std::string, OrderedJson>> FindRig(const fs::path &versionFolder, const OrderedJson &manifest, std::string_view id) {
      return FindRecord(versionFolder, manifest, "rigs2d", "rigId", id);
    }
  } // namespace

  fs::path RigsFolder(const fs::path &root, std::string_view project) {
    return root / "Games" / "Projects" / ".ae-characterlab" / AeProject::Text::PathFromUtf8(project) / "rigs";
  }

  fs::path RigPreviewFolder(const fs::path &root, std::string_view project) {
    return root / "Games" / "Projects" / ".ae-characterlab" / AeProject::Text::PathFromUtf8(project) / "rig-preview";
  }

  bool ValidRigFileName(std::string_view id, std::string &problem) {
    if (!CharacterIds::IsLocal(id)) {
      problem = "a rig ID uses lowercase ASCII letters, digits, '.', '_' or '-', starts with a letter and has at most 64 characters";
      return false;
    }
    // Windows reserva estos nombres para dispositivos, también con extensión: «con.v1.json» no es un archivo.
    static const std::set<std::string> RESERVED = {"con", "prn", "aux", "nul", "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9",
                                                   "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9"};
    if (RESERVED.contains(Lower(id.substr(0, id.find('.'))))) {
      problem = "'" + std::string(id) + "' starts with a device name reserved by Windows";
      return false;
    }
    return true;
  }

  std::vector<std::string> ListRigDrafts(const fs::path &folder) {
    std::vector<std::string> ids;
    std::error_code error;
    for (const fs::directory_entry &entry : fs::directory_iterator(folder, error)) {
      std::error_code kind;
      if (!entry.is_regular_file(kind) || entry.path().extension() != ".json") {
        continue; // los temporales y los bloqueos de un guardado no son rigs
      }
      const std::string id = AeProject::Text::PathToUtf8(entry.path().stem());
      if (CharacterIds::IsLocal(id)) {
        ids.push_back(id);
      }
    }
    std::ranges::sort(ids);
    return ids;
  }

  std::string SaveRigDraft(const fs::path &folder, const RigDraft &rig) {
    std::string problem;
    if (!ValidRigFileName(rig.id, problem)) {
      return problem;
    }
    try {
      fs::create_directories(folder);
    } catch (const std::exception &cause) {
      return AeProject::Text::PathToUtf8(folder) + ": " + cause.what();
    }
    return WriteAtomically(folder / AeProject::Text::PathFromUtf8(rig.id + ".json"), RigBytes(rig));
  }

  std::optional<RigDraft> LoadRigDraft(const fs::path &folder, std::string_view id, std::string &problem) {
    if (!ValidRigFileName(id, problem)) {
      return std::nullopt;
    }
    const fs::path file = folder / AeProject::Text::PathFromUtf8(std::string(id) + ".json");
    const std::optional<std::string> bytes = AeProject::Files::Read(file);
    if (!bytes) {
      problem = AeProject::Text::PathToUtf8(file) + ": could not be read";
      return std::nullopt;
    }
    const OrderedJson json = OrderedJson::parse(*bytes, nullptr, false);
    if (json.is_discarded()) {
      problem = AeProject::Text::PathToUtf8(file) + ": is not valid JSON";
      return std::nullopt;
    }
    std::optional<RigDraft> rig = ReadRig(json, problem);
    if (!rig) {
      problem = AeProject::Text::PathToUtf8(file) + ": " + problem;
      return std::nullopt;
    }
    if (rig->id != id) {
      problem = AeProject::Text::PathToUtf8(file) + ": holds the rig '" + rig->id + "', not '" + std::string(id) + "'";
      return std::nullopt;
    }
    return rig;
  }

  std::optional<OrderedJson> PublishedRig(const fs::path &content, const AeProject::CharacterCatalogRef &catalog, std::string_view id, std::string &file,
                                          std::string &problem) {
    const std::optional<std::string> bytes = AeProject::Files::Read(Under(content, catalog.manifest));
    const OrderedJson manifest = bytes ? OrderedJson::parse(*bytes, nullptr, false) : OrderedJson();
    if (manifest.is_discarded() || !manifest.is_object()) {
      problem = catalog.manifest + ": is not a catalog manifest";
      return std::nullopt;
    }
    std::optional<std::pair<std::string, OrderedJson>> found = FindRig(Under(content, FolderOf(catalog.manifest)), manifest, id);
    if (!found) {
      problem = "the catalog " + catalog.catalogId + "@" + catalog.catalogVersion + " does not publish the rig '" + std::string(id) + "'";
      return std::nullopt;
    }
    file = found->first;
    return std::move(found->second);
  }

  std::optional<OrderedJson> PublishedTemplate(const fs::path &content, const AeProject::CharacterCatalogRef &catalog, std::string_view id, std::string &file,
                                               std::string &problem) {
    const std::optional<std::string> bytes = AeProject::Files::Read(Under(content, catalog.manifest));
    const OrderedJson manifest = bytes ? OrderedJson::parse(*bytes, nullptr, false) : OrderedJson();
    if (manifest.is_discarded() || !manifest.is_object()) {
      problem = catalog.manifest + ": is not a catalog manifest";
      return std::nullopt;
    }
    std::optional<std::pair<std::string, OrderedJson>> found = FindRecord(Under(content, FolderOf(catalog.manifest)), manifest, "rigTemplates", "templateId", id);
    if (!found) {
      problem = "the catalog " + catalog.catalogId + "@" + catalog.catalogVersion + " does not publish the rig template '" + std::string(id) + "'";
      return std::nullopt;
    }
    file = found->first;
    return std::move(found->second);
  }

  RigCheck CheckRig(const fs::path &root, const AeProject::CharacterCatalogRef &reference, const RigDraft &rig, const fs::path &folder) {
    RigCheck check;
    try {
      if (!AeProject::Files::RemoveTree(folder)) {
        check.problems.push_back(AeProject::Text::PathToUtf8(folder) + ": the previous check could not be removed");
        return check;
      }
      const fs::path content = folder / "Content";
      const fs::path characters = root / "Content" / "Characters";
      if (!fs::is_directory(characters)) {
        check.problems.push_back(AeProject::Text::PathToUtf8(characters) + ": does not exist");
        return check;
      }
      CopyTree(characters, content / "Characters");
      for (const fs::directory_entry &entry : fs::directory_iterator(characters)) {
        const fs::path textures = root / "Content" / "Textures" / entry.path().filename();
        if (entry.is_directory() && !AeProject::Files::IsLink(entry.path()) && fs::is_directory(textures) && !AeProject::Files::IsLink(textures)) {
          CopyTree(textures, content / "Textures" / entry.path().filename());
        }
      }
      // El manifiesto del candidato: el rig sustituye al publicado con su ID o se añade a rigs2d.
      const fs::path manifestFile = Under(content, reference.manifest);
      const std::optional<std::string> manifestBytes = AeProject::Files::Read(manifestFile);
      OrderedJson manifest = manifestBytes ? OrderedJson::parse(*manifestBytes, nullptr, false) : OrderedJson();
      if (manifest.is_discarded() || !manifest.is_object() || !manifest.contains("rigs2d") || !manifest["rigs2d"].is_array()) {
        check.problems.push_back(reference.manifest + ": is not a catalog manifest with a list of rigs2d");
        return check;
      }
      const fs::path versionFolder = Under(content, FolderOf(reference.manifest));
      std::string file;
      if (const std::optional<std::pair<std::string, OrderedJson>> found = FindRig(versionFolder, manifest, rig.id)) {
        file = found->first;
      } else {
        file = "rigs/" + rig.id + ".json";
        if (fs::exists(Under(versionFolder, file))) {
          check.problems.push_back(FolderOf(reference.manifest) + "/" + file + ": the catalog already has this file for another rig");
          return check;
        }
        manifest["rigs2d"].push_back(file);
        AeProject::Files::Write(manifestFile, manifest.dump(2) + "\n");
      }
      AeProject::Files::Write(Under(versionFolder, file), RigBytes(rig));
      CharacterProblems problems;
      CharacterCatalogReference engine;
      engine.catalogId = reference.catalogId;
      engine.catalogVersion = reference.catalogVersion;
      engine.manifest = reference.manifest;
      check.catalog = CharacterCatalog2D::Load(content, engine, problems);
      for (const CharacterProblem &problem : problems) {
        check.problems.push_back(DescribeCharacterProblem(problem));
      }
      if (!check.catalog && check.problems.empty()) {
        check.problems.push_back("the candidate catalog does not validate");
      }
      check.content = content;
    } catch (const std::exception &cause) {
      check.catalog.reset();
      check.problems.push_back(std::string("the candidate could not be written: ") + cause.what());
    }
    return check;
  }
} // namespace AeCharacterLab
