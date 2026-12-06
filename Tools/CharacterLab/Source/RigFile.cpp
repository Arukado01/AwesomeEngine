#include "CharacterLab/RigFile.h"
#include "CharacterLab/DrawingFile.h"

#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <cctype>
#include <exception>
#include <map>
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

    // Copia una carpeta sin seguir enlaces hacia el catálogo activo.
    void CopyTree(const fs::path &from, const fs::path &to) {
      fs::create_directories(to);
      fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::skip_symlinks);
    }

    fs::path Under(const fs::path &base, const std::string &relative) { return base / AeProject::Text::PathFromUtf8(relative); }

    // Carpeta de la versión de un manifiesto.
    std::string FolderOf(const std::string &manifest) {
      const std::size_t slash = manifest.rfind('/');
      return slash == std::string::npos ? std::string() : manifest.substr(0, slash);
    }

    // Registro de rigs2d o rigTemplates con ese ID.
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
    // Nombres reservados de Windows.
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
        continue; // temporales y bloqueos no son rigs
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
    return WriteAtomically(folder / AeProject::Text::PathFromUtf8(rig.id + ".json"), DraftBytes(rig));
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

  std::optional<RigChanges> PlanRigChanges(const fs::path &versionFolder, const OrderedJson &manifest, const RigDraft &rig, std::string &problem) {
    RigChanges changes;
    std::optional<RigDraft> before; // el rig publicado, si lo hay y se puede leer
    if (const std::optional<std::pair<std::string, OrderedJson>> found = FindRig(versionFolder, manifest, rig.id)) {
      changes.rigFile = found->first;
      changes.rigEdit = true;
      std::string ignored;
      before = ReadRig(found->second, ignored);
    } else {
      changes.rigFile = "rigs/" + rig.id + ".json";
      if (fs::exists(Under(versionFolder, changes.rigFile))) {
        problem = changes.rigFile + ": the catalog already has this file for another rig";
        return std::nullopt;
      }
    }
    // Clips nuevos se citan y cambiados se sustituyen.
    std::map<std::string, int> frames; // cuadros de cada clip tal como quedará
    for (const auto &[id, clip] : rig.clips) {
      frames[id] = clip.frames;
      CatalogFile file;
      file.bytes = ClipBytes(clip);
      if (const std::optional<std::pair<std::string, OrderedJson>> found = FindRecord(versionFolder, manifest, "clips2d", "clipId", id)) {
        std::string ignored;
        const std::optional<CharacterClip2D> published = ReadClip(found->second, ignored);
        if (published && *published == clip) {
          continue;
        }
        file.path = found->first;
        file.replaces = true;
        if (!published || published->frames != clip.frames) {
          changes.reframed.push_back(id);
        }
        changes.notes.push_back("clip " + id + ": " + std::to_string(clip.frames) + " frames at " + ClipJson(clip)["fps"].dump() + " fps");
      } else {
        file.path = "clips/" + id + ".json";
        if (fs::exists(Under(versionFolder, file.path))) {
          problem = file.path + ": the catalog already has this file for another clip";
          return std::nullopt;
        }
        changes.newClips.push_back(file.path);
        changes.notes.push_back("new clip " + id + ": " + std::to_string(clip.frames) + " frames at " + ClipJson(clip)["fps"].dump() + " fps");
      }
      changes.files.push_back(std::move(file));
    }
    for (const auto &[action, clip] : rig.actions) {
      if (frames.contains(clip)) {
        continue;
      }
      if (const std::optional<std::pair<std::string, OrderedJson>> found = FindRecord(versionFolder, manifest, "clips2d", "clipId", clip)) {
        if (found->second.contains("frames") && found->second["frames"].is_number_integer()) {
          frames[clip] = found->second["frames"].get<int>();
        }
      }
    }
    if (!changes.rigEdit) {
      return changes; // un rig nuevo aún no tiene piezas
    }
    // Piezas propias de las definiciones del rig.
    std::vector<std::string> parts;
    if (manifest.contains("definitions") && manifest["definitions"].is_array()) {
      for (const OrderedJson &entry : manifest["definitions"]) {
        const std::optional<std::string> bytes = entry.is_string() ? AeProject::Files::Read(Under(versionFolder, entry.get<std::string>())) : std::nullopt;
        const OrderedJson definition = bytes ? OrderedJson::parse(*bytes, nullptr, false) : OrderedJson();
        if (!definition.is_object() || !definition.contains("representations") || !definition["representations"].is_object() ||
            definition["representations"].value("2d", std::string()) != rig.id || !definition.contains("slots") || !definition["slots"].is_array()) {
          continue;
        }
        for (const OrderedJson &slot : definition["slots"]) {
          if (!slot.is_object() || !slot.contains("accepts") || !slot["accepts"].is_array()) {
            continue;
          }
          for (const OrderedJson &accepted : slot["accepts"]) {
            // Una pieza importada no se cambia aquí.
            if (accepted.is_string() && accepted.get<std::string>().find(':') == std::string::npos && std::ranges::find(parts, accepted.get<std::string>()) == parts.end()) {
              parts.push_back(accepted.get<std::string>());
            }
          }
        }
      }
    }
    for (const std::string &part : parts) {
      std::optional<std::pair<std::string, OrderedJson>> found = FindRecord(versionFolder, manifest, "parts", "partId", part);
      if (!found || !found->second.contains("representations") || !found->second["representations"].is_object() || !found->second["representations"].contains("2d") ||
          !found->second["representations"]["2d"].is_object() || !found->second["representations"]["2d"].contains("fragments") ||
          !found->second["representations"]["2d"]["fragments"].is_array()) {
        continue;
      }
      std::set<std::string> touched;
      for (OrderedJson &fragment : found->second["representations"]["2d"]["fragments"]) {
        if (!fragment.is_object() || !fragment.contains("poses") || !fragment["poses"].is_object()) {
          continue;
        }
        OrderedJson &poses = fragment["poses"];
        for (const auto &[action, clip] : rig.actions) {
          const auto count = frames.find(clip);
          if (count == frames.end() || count->second < 1) {
            continue;
          }
          const std::size_t wanted = static_cast<std::size_t>(count->second);
          // Lo ya dibujado sigue a sus cuadros.
          if (poses.contains(action) && poses[action].is_object()) {
            const auto sources = rig.frameSources.find(clip);
            for (auto &view : poses[action].items()) {
              const OrderedJson list = view.value();
              if (!list.is_array() || list.empty() || list.size() == wanted) {
                continue;
              }
              OrderedJson next = OrderedJson::array();
              for (std::size_t i = 0; i < wanted; ++i) {
                const std::size_t from = sources != rig.frameSources.end() && sources->second.size() == wanted ? static_cast<std::size_t>(sources->second[i]) : i;
                next.push_back(list[std::min(from, list.size() - 1)]);
              }
              view.value() = std::move(next);
              touched.insert(action);
            }
          }
          // Pistas de pieza del borrador.
          const std::string fragmentId = fragment.value("fragmentId", std::string());
          for (std::size_t v = 0; v < CHARACTER_VIEW_COUNT; ++v) {
            const CharacterView view = static_cast<CharacterView>(v);
            const auto chosen = rig.pieces.find(PieceKey(part, fragmentId, action, view));
            if (chosen == rig.pieces.end() || chosen->second.size() != wanted || rig.Pose(action, view) == nullptr) {
              continue;
            }
            const OrderedJson list = chosen->second;
            const std::string name(CharacterViewName(view));
            if (!poses.contains(action) || !poses[action].is_object() || !poses[action].contains(name) || poses[action][name] != list) {
              poses[action][name] = list;
              touched.insert(action);
            }
          }
          // Lo nuevo del rig sostiene el dibujo de reposo.
          for (std::size_t v = 0; before && v < CHARACTER_VIEW_COUNT; ++v) {
            const CharacterView view = static_cast<CharacterView>(v);
            const std::string name(CharacterViewName(view));
            if (rig.Pose(action, view) == nullptr || before->Pose(action, view) != nullptr ||
                (poses.contains(action) && poses[action].is_object() && poses[action].contains(name))) {
              continue;
            }
            // Reposo de idle o de la primera acción alfabética.
            const OrderedJson *reference = nullptr;
            std::string referenceAction;
            for (const auto &other : poses.items()) {
              if (!other.value().is_object() || !other.value().contains(name) || referenceAction == "idle") {
                continue;
              }
              if (reference == nullptr || other.key() == "idle" || other.key() < referenceAction) {
                reference = &other.value()[name];
                referenceAction = other.key();
              }
            }
            if (reference == nullptr || !reference->is_array() || reference->empty()) {
              continue;
            }
            OrderedJson held = OrderedJson::array();
            for (std::size_t i = 0; i < wanted; ++i) {
              held.push_back((*reference)[0]);
            }
            poses[action][name] = std::move(held);
            touched.insert(action);
          }
        }
      }
      if (!touched.empty()) {
        std::string actions;
        for (const std::string &action : touched) {
          actions += (actions.empty() ? "" : ", ") + action;
        }
        CatalogFile file;
        file.path = found->first;
        file.bytes = found->second.dump(2) + "\n";
        file.replaces = true;
        changes.files.push_back(std::move(file));
        changes.notes.push_back("part " + part + ": its drawings follow the frames of " + actions);
      }
    }
    return changes;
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
      // El rig sustituye al publicado o se añade.
      const fs::path manifestFile = Under(content, reference.manifest);
      const std::optional<std::string> manifestBytes = AeProject::Files::Read(manifestFile);
      OrderedJson manifest = manifestBytes ? OrderedJson::parse(*manifestBytes, nullptr, false) : OrderedJson();
      if (manifest.is_discarded() || !manifest.is_object() || !manifest.contains("rigs2d") || !manifest["rigs2d"].is_array()) {
        check.problems.push_back(reference.manifest + ": is not a catalog manifest with a list of rigs2d");
        return check;
      }
      // Lo mismo que escribiría la publicación.
      const fs::path versionFolder = Under(content, FolderOf(reference.manifest));
      std::string problem;
      const std::optional<RigChanges> changes = PlanRigChanges(versionFolder, manifest, rig, problem);
      if (!changes) {
        check.problems.push_back(FolderOf(reference.manifest) + "/" + problem);
        return check;
      }
      if (!changes->rigEdit) {
        manifest["rigs2d"].push_back(changes->rigFile);
      }
      for (const std::string &clip : changes->newClips) {
        if (!manifest.contains("clips2d") || !manifest["clips2d"].is_array()) {
          manifest["clips2d"] = OrderedJson::array();
        }
        manifest["clips2d"].push_back(clip);
      }
      if (!changes->rigEdit || !changes->newClips.empty()) {
        AeProject::Files::Write(manifestFile, manifest.dump(2) + "\n");
      }
      AeProject::Files::Write(Under(versionFolder, changes->rigFile), RigBytes(rig));
      for (const CatalogFile &file : changes->files) {
        AeProject::Files::Write(Under(versionFolder, file.path), file.bytes);
      }
      check.notes = changes->notes;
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
