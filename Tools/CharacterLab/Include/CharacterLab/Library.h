#pragma once

#include "CharacterLab/Publish.h"

#include "Graphics/Characters/CharacterCatalog2D.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// La biblioteca de recursos (5E.3, Docs 04 §14.2): lo que ofrecen el catálogo del proyecto, los paquetes compartidos de la raíz y las paletas
// de sus proyectos, por tipo y con búsqueda. Es una vista sobre los mismos catálogos: insertar y publicar pasan por las publicaciones de siempre.
namespace AeCharacterLab {
  // Los nueve tipos de recursos de la fábrica (04 §14.2).
  enum class LibraryKind { Anatomy, Clothing, Weapon, Accessory, Rig, Clip, Palette, Family, Perspective };
  inline constexpr std::size_t LIBRARY_KINDS = 9;

  struct LibraryItem {
    LibraryKind kind = LibraryKind::Anatomy;
    std::string id;
    std::string origin; // vacío: del catálogo del proyecto; «catalogId@versión» de un paquete compartido; o el proyecto dueño de una paleta
    std::string package; // el catalogId del paquete compartido del que sale; vacío si no sale de uno
    std::string tags; // lo que lo distingue, para buscarlo: su slot, su familia, su proyección

    bool operator==(const LibraryItem &) const = default;
  };

  // De qué tipo es una pieza, por su slot (04 §10.1): anatomía, ropa y armaduras, armas y lo que se agarra, o accesorios.
  LibraryKind PartKind(std::string_view slot);

  // Los recursos del catálogo del proyecto y de cada paquete compartido que valida, y las paletas de los proyectos de la raíz; palettes son
  // pares de proyecto y nombre. Sin repetir, en un orden fijo: por tipo, del proyecto antes que de los paquetes, y por ID.
  struct ProjectPalette {
    std::string project;
    std::string name;
  };
  std::vector<LibraryItem> LibraryItems(const CharacterCatalog2D &project, const std::vector<SharedPackage> &packages, std::string_view selected,
                                        const std::vector<ProjectPalette> &palettes);

  // Los que son de ese tipo, si se pide uno, y llevan el texto en su ID, su origen o sus etiquetas, sin distinguir mayúsculas.
  std::vector<LibraryItem> FilterLibrary(const std::vector<LibraryItem> &items, std::optional<LibraryKind> kind, std::string_view text);

  // Las paletas de todos los proyectos de la raíz que tienen alguna.
  std::vector<ProjectPalette> RootPalettes(const std::filesystem::path &root, const std::vector<std::string> &projects);
  // Copia una paleta de otro proyecto a este, con su nombre; vacío si salió bien. No pisa una que ya exista.
  std::string CopyPalette(const std::filesystem::path &root, std::string_view from, std::string_view to, std::string_view name);
  // Cómo importa ya el catálogo de un proyecto un paquete compartido: con qué alias, qué versión y qué piezas; vacío si no lo importa.
  struct DeclaredImport {
    std::string alias;
    std::string version;
    std::vector<std::string> exports;
  };
  std::optional<DeclaredImport> ImportOf(const std::filesystem::path &root, const AeProject::CharacterCatalogRef &catalog, std::string_view package);
} // namespace AeCharacterLab
