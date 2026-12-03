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

// Catálogo candidato con la pieza, validado fuera de Content.
namespace AeCharacterLab {
  inline constexpr std::string_view PREVIEW_DEFINITION = "characterlab.preview"; // solo existe en el candidato

  struct CandidateCheck {
    std::shared_ptr<const CharacterCatalog2D> catalog; // vacío si no valida
    std::vector<std::string> problems; // una línea por problema
    std::size_t page = 0; // índice de la página de la hoja en catalog->Pages()
    std::size_t regions = 0; // regiones de la pieza preparada
    std::filesystem::path content; // carpeta Content/ del candidato
  };

  // Carpeta preview del candidato, rehecha en cada comprobación.
  std::filesystem::path PreviewFolder(const std::filesystem::path &root, std::string_view project);
  // Valida la pieza en una copia del catálogo.
  CandidateCheck CheckCandidate(const std::filesystem::path &root, const AeProject::CharacterCatalogRef &reference, const ImportSheet &sheet,
                                std::string_view name, const std::filesystem::path &png, const std::filesystem::path &folder);
} // namespace AeCharacterLab
