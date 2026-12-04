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

  // Slot ensamblado y su pieza.
  struct CandidateSlot {
    std::string slot;
    std::string part;

    bool operator==(const CandidateSlot &) const = default;
  };

  struct CandidateCheck {
    std::shared_ptr<const CharacterCatalog2D> catalog; // vacío si no valida
    std::vector<std::string> problems; // una línea por problema
    std::size_t page = 0; // índice de la página de la hoja en catalog->Pages()
    std::size_t regions = 0; // regiones de la pieza preparada
    std::filesystem::path content; // carpeta Content/ del candidato
    // Pieza con el resto del catálogo, o sola si no vale.
    std::shared_ptr<const CharacterCatalog2D> assembled; // vacío si no hay otras piezas o si no valida
    std::vector<CandidateSlot> slots; // slots ensamblados en orden de la definición
    std::size_t assembledPage = 0; // índice de la página de la hoja en assembled->Pages()
    std::filesystem::path assembledContent; // su carpeta Content/, con las páginas de las otras piezas
    std::string assemblyProblem; // por qué no vale la vista ensamblada
  };

  // Carpeta preview del candidato, rehecha en cada comprobación.
  std::filesystem::path PreviewFolder(const std::filesystem::path &root, std::string_view project);
  // Slots de la vista ensamblada con la pieza y el resto.
  std::vector<CandidateSlot> AssemblySlots(const CharacterCatalog2D &catalog, const PartSpec &part);
  // Valida la pieza en una copia del catálogo.
  CandidateCheck CheckCandidate(const std::filesystem::path &root, const AeProject::CharacterCatalogRef &reference, const ImportSheet &sheet,
                                std::string_view name, const std::filesystem::path &png, const std::filesystem::path &folder,
                                const std::vector<CandidateSlot> &slots = {});
} // namespace AeCharacterLab
