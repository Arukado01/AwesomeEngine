#pragma once

#include "CharacterLab/Publish.h"

#include "Graphics/Characters/CharacterCatalog2D.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Biblioteca de recursos del proyecto y la raíz.
namespace AeCharacterLab {
  // Los nueve tipos de recursos de la fábrica.
  enum class LibraryKind { Anatomy, Clothing, Weapon, Accessory, Rig, Clip, Palette, Family, Perspective };
  inline constexpr std::size_t LIBRARY_KINDS = 9;

  struct LibraryItem {
    LibraryKind kind = LibraryKind::Anatomy;
    std::string id;
    std::string origin; // proyecto, paquete o dueño de la paleta
    std::string package; // catalogId del paquete de origen
    std::string tags; // etiquetas para buscarlo

    bool operator==(const LibraryItem &) const = default;
  };

  // Tipo de pieza según su slot.
  LibraryKind PartKind(std::string_view slot);

  // Recursos y paletas en un orden fijo sin repetir.
  struct ProjectPalette {
    std::string project;
    std::string name;
  };
  std::vector<LibraryItem> LibraryItems(const CharacterCatalog2D &project, const std::vector<SharedPackage> &packages, std::string_view selected,
                                        const std::vector<ProjectPalette> &palettes);

  // Filtra por tipo y texto sin mayúsculas.
  std::vector<LibraryItem> FilterLibrary(const std::vector<LibraryItem> &items, std::optional<LibraryKind> kind, std::string_view text);

  // Paletas de los proyectos de la raíz.
  std::vector<ProjectPalette> RootPalettes(const std::filesystem::path &root, const std::vector<std::string> &projects);
  // Copia una paleta de otro proyecto sin pisar.
  std::string CopyPalette(const std::filesystem::path &root, std::string_view from, std::string_view to, std::string_view name);
  // Importación de un paquete compartido ya declarada.
  struct DeclaredImport {
    std::string alias;
    std::string version;
    std::vector<std::string> exports;
  };
  std::optional<DeclaredImport> ImportOf(const std::filesystem::path &root, const AeProject::CharacterCatalogRef &catalog, std::string_view package);
} // namespace AeCharacterLab
