#pragma once

#include "CharacterLab/ImportSheet.h"

#include "Graphics/Characters/CharacterCatalog2D.h"
#include "ProjectGenerator/Descriptor.h"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// Catálogo candidato de la mesa (Docs 04 §6.1 y §6.3): el del proyecto con la pieza preparada, su página y una definición de vista previa,
// escrito fuera de Content/ y validado entero por el Character System. No toca el catálogo activo ni publica nada (eso es 5B.4).
namespace AeCharacterLab {
  inline constexpr std::string_view PREVIEW_DEFINITION = "characterlab.preview"; // solo existe en el candidato

  struct CandidateCheck {
    std::shared_ptr<const CharacterCatalog2D> catalog; // vacío si no valida
    std::vector<std::string> problems; // de la preparación o del Character System, una línea por problema
    std::size_t page = 0; // índice de la página de la hoja en catalog->Pages()
    std::size_t regions = 0; // regiones de la pieza preparada
    std::filesystem::path content; // carpeta Content/ del candidato
  };

  // Carpeta del candidato de un proyecto: <raíz>/Games/Projects/.ae-characterlab/<ID>/preview/; se rehace en cada comprobación.
  std::filesystem::path PreviewFolder(const std::filesystem::path &root, std::string_view project);
  // Copia los catálogos de la raíz en folder, añade la pieza de la hoja (name y su PNG) y lo carga con el Character System.
  CandidateCheck CheckCandidate(const std::filesystem::path &root, const AeProject::CharacterCatalogRef &reference, const ImportSheet &sheet,
                                std::string_view name, const std::filesystem::path &png, const std::filesystem::path &folder);
} // namespace AeCharacterLab
