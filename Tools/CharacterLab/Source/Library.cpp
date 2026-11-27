#include "CharacterLab/Library.h"
#include "CharacterLab/Palette.h"

#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <initializer_list>
#include <map>
#include <tuple>
#include <utility>

namespace AeCharacterLab {
  namespace {
    namespace fs = std::filesystem;

    bool AnyOf(std::string_view text, std::initializer_list<std::string_view> names) {
      return std::ranges::any_of(names, [text](std::string_view name) { return text == name; });
    }

    void Add(std::vector<LibraryItem> &items, LibraryKind kind, std::string id, const std::string &origin, const std::string &package, std::string tags) {
      LibraryItem item;
      item.kind = kind;
      item.id = std::move(id);
      item.origin = origin;
      item.package = package;
      item.tags = std::move(tags);
      if (std::ranges::find(items, item) == items.end()) {
        items.push_back(std::move(item));
      }
    }

    // Una lista separada por comas, sin repetir.
    void Join(std::string &list, const std::string &value) {
      if ((", " + list + ", ").find(", " + value + ", ") == std::string::npos) {
        list += (list.empty() ? "" : ", ") + value;
      }
    }

    // Lo que publica un catálogo: sus piezas propias y sus plantillas. Las piezas que importa son de su paquete, no suyas.
    void AddCatalog(std::vector<LibraryItem> &items, const CharacterCatalog2D &catalog, const std::string &origin, const std::string &package) {
      for (const CharacterPart &part : catalog.Model().Parts()) {
        if (CharacterIds::Alias(part.id).empty()) {
          Add(items, PartKind(part.slot), part.id, origin, package, part.slot);
        }
      }
      for (const CharacterRigTemplate2D &entry : catalog.RigTemplates()) {
        Add(items, LibraryKind::Rig, entry.rig.id, origin, package, entry.rig.projection);
      }
      for (const CharacterClipTemplate2D &entry : catalog.ClipTemplates()) {
        Add(items, LibraryKind::Clip, entry.clip.id, origin, package, std::string());
      }
    }
  } // namespace

  LibraryKind PartKind(std::string_view slot) {
    // Cuenta la primera palabra del slot: «tool.right» es lo que se lleva en la mano, sea cual sea.
    const std::string lower = AeProject::Text::Lower(slot.substr(0, slot.find('.')));
    if (AnyOf(lower, {"weapon", "shield", "tool", "held"})) {
      return LibraryKind::Weapon;
    }
    if (AnyOf(lower, {"armor", "armour", "helmet", "clothes", "clothing", "outfit", "cape", "shirt", "pants", "boots", "gloves"})) {
      return LibraryKind::Clothing;
    }
    if (AnyOf(lower, {"head", "face", "eyes", "hair", "neck", "torso", "body", "arms", "arm", "hands", "hand", "legs", "leg", "feet", "foot"})) {
      return LibraryKind::Anatomy;
    }
    return LibraryKind::Accessory;
  }

  std::vector<LibraryItem> LibraryItems(const CharacterCatalog2D &project, const std::vector<SharedPackage> &packages, std::string_view selected,
                                        const std::vector<ProjectPalette> &palettes) {
    std::vector<LibraryItem> items;
    AddCatalog(items, project, std::string(), std::string());
    // Las familias anatómicas, con las definiciones de cada una, y los perfiles de perspectiva, con los rigs y las plantillas de cada uno.
    std::map<std::string, std::string> families;
    for (const CharacterDefinition &definition : project.Model().Definitions()) {
      Join(families[definition.family], definition.id);
    }
    for (const auto &[family, definitions] : families) {
      Add(items, LibraryKind::Family, family, std::string(), std::string(), definitions);
    }
    std::map<std::string, std::string> projections;
    for (const CharacterRig2D &rig : project.Rigs()) {
      Join(projections[rig.projection], rig.id);
    }
    for (const CharacterRigTemplate2D &entry : project.RigTemplates()) {
      Join(projections[entry.rig.projection], entry.rig.id);
    }
    for (const auto &[projection, rigs] : projections) {
      Add(items, LibraryKind::Perspective, projection, std::string(), std::string(), rigs);
    }
    for (const SharedPackage &package : packages) {
      if (!package.catalog) {
        continue;
      }
      AddCatalog(items, *package.catalog, package.catalog->Identity(), package.reference.catalogId);
      std::map<std::string, std::string> shared;
      for (const CharacterRigTemplate2D &entry : package.catalog->RigTemplates()) {
        Join(shared[entry.rig.projection], entry.rig.id);
      }
      for (const auto &[projection, rigs] : shared) {
        Add(items, LibraryKind::Perspective, projection, package.catalog->Identity(), package.reference.catalogId, rigs);
      }
    }
    for (const ProjectPalette &palette : palettes) {
      Add(items, LibraryKind::Palette, palette.name, palette.project == selected ? std::string() : palette.project, std::string(), std::string());
    }
    // Por tipo, lo del proyecto antes que lo de fuera, y por ID: la lista sale igual cada vez.
    std::ranges::stable_sort(items, [](const LibraryItem &a, const LibraryItem &b) {
      return std::tuple(static_cast<int>(a.kind), !a.origin.empty(), a.origin, a.id) < std::tuple(static_cast<int>(b.kind), !b.origin.empty(), b.origin, b.id);
    });
    return items;
  }

  std::vector<LibraryItem> FilterLibrary(const std::vector<LibraryItem> &items, std::optional<LibraryKind> kind, std::string_view text) {
    const std::string wanted = AeProject::Text::Lower(text);
    std::vector<LibraryItem> found;
    for (const LibraryItem &item : items) {
      if (kind && item.kind != *kind) {
        continue;
      }
      if (wanted.empty() || AeProject::Text::Lower(item.id).find(wanted) != std::string::npos || AeProject::Text::Lower(item.origin).find(wanted) != std::string::npos ||
          AeProject::Text::Lower(item.tags).find(wanted) != std::string::npos) {
        found.push_back(item);
      }
    }
    return found;
  }

  std::vector<ProjectPalette> RootPalettes(const fs::path &root, const std::vector<std::string> &projects) {
    std::vector<ProjectPalette> palettes;
    for (const std::string &project : projects) {
      for (const std::string &name : ListPalettes(PalettesFolder(root, project))) {
        ProjectPalette palette;
        palette.project = project;
        palette.name = name;
        palettes.push_back(std::move(palette));
      }
    }
    return palettes;
  }

  std::string CopyPalette(const fs::path &root, std::string_view from, std::string_view to, std::string_view name) {
    if (from == to) {
      return "the palette '" + std::string(name) + "' already belongs to this project";
    }
    const fs::path file = AeProject::Text::PathFromUtf8(std::string(name) + ".json");
    std::string problem;
    const std::optional<Palette> palette = LoadPalette(PalettesFolder(root, from) / file, problem);
    if (!palette) {
      return problem;
    }
    const fs::path target = PalettesFolder(root, to) / file;
    std::error_code error;
    if (fs::exists(target, error)) {
      return "the project already has a palette named '" + std::string(name) + "'";
    }
    fs::create_directories(target.parent_path(), error);
    return SavePalette(target, *palette);
  }

  std::optional<DeclaredImport> ImportOf(const fs::path &root, const AeProject::CharacterCatalogRef &catalog, std::string_view package) {
    const std::optional<std::string> bytes = AeProject::Files::Read(root / "Content" / AeProject::Text::PathFromUtf8(catalog.manifest));
    const nlohmann::ordered_json manifest = bytes ? nlohmann::ordered_json::parse(*bytes, nullptr, false) : nlohmann::ordered_json();
    if (!manifest.is_object() || !manifest.contains("imports") || !manifest["imports"].is_array()) {
      return std::nullopt;
    }
    for (const nlohmann::ordered_json &item : manifest["imports"]) {
      if (!item.is_object() || !item.contains("catalogId") || !item["catalogId"].is_string() || item["catalogId"].get<std::string>() != package) {
        continue;
      }
      DeclaredImport declared;
      if (item.contains("alias") && item["alias"].is_string()) {
        declared.alias = item["alias"].get<std::string>();
      }
      if (item.contains("catalogVersion") && item["catalogVersion"].is_string()) {
        declared.version = item["catalogVersion"].get<std::string>();
      }
      if (item.contains("exports") && item["exports"].is_array()) {
        for (const nlohmann::ordered_json &part : item["exports"]) {
          if (part.is_string()) {
            declared.exports.push_back(part.get<std::string>());
          }
        }
      }
      return declared;
    }
    return std::nullopt;
  }
} // namespace AeCharacterLab
