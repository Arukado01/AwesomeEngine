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

  // Un slot de la vista ensamblada (FAB-02) y la pieza que lo ocupa.
  struct CandidateSlot {
    std::string slot;
    std::string part;

    bool operator==(const CandidateSlot &) const = default;
  };

  struct CandidateCheck {
    std::shared_ptr<const CharacterCatalog2D> catalog; // vacío si no valida
    std::vector<std::string> problems; // de la preparación o del Character System, una línea por problema
    std::size_t page = 0; // índice de la página de la hoja en catalog->Pages()
    std::size_t regions = 0; // regiones de la pieza preparada
    std::filesystem::path content; // carpeta Content/ del candidato
    // Vista ensamblada: la pieza con las del catálogo en los otros slots de su definición. No decide la validación: si no vale, se ve sola.
    std::shared_ptr<const CharacterCatalog2D> assembled; // vacío si no hay otras piezas o si no valida
    std::vector<CandidateSlot> slots; // los de la vista ensamblada, en el orden de la definición
    std::size_t assembledPage = 0; // índice de la página de la hoja en assembled->Pages()
    std::filesystem::path assembledContent; // su carpeta Content/, con las páginas de las otras piezas
    std::string assemblyProblem; // por qué la vista ensamblada no vale, si había otras piezas
  };

  // Carpeta del candidato de un proyecto: <raíz>/Games/Projects/.ae-characterlab/<ID>/preview/; se rehace en cada comprobación.
  std::filesystem::path PreviewFolder(const std::filesystem::path &root, std::string_view project);
  // Los slots de la vista ensamblada: los de la definición activa, la primera del catálogo con el rig y el slot de la pieza, en su orden.
  // El de la pieza la lleva a ella; cada uno de los otros, la última pieza del catálogo que lo ocupa, admite la familia de la definición y
  // tiene arte 2D; los que no tienen ninguna se quedan fuera. Vacío si no hay definición activa o ningún otro slot tiene pieza.
  std::vector<CandidateSlot> AssemblySlots(const CharacterCatalog2D &catalog, const PartSpec &part);
  // Copia los catálogos de la raíz en folder, añade la pieza de la hoja (name y su PNG) y lo carga con el Character System.
  // Con slots, si la pieza vale, carga además en folder/assembly la vista ensamblada.
  CandidateCheck CheckCandidate(const std::filesystem::path &root, const AeProject::CharacterCatalogRef &reference, const ImportSheet &sheet,
                                std::string_view name, const std::filesystem::path &png, const std::filesystem::path &folder,
                                const std::vector<CandidateSlot> &slots = {});
} // namespace AeCharacterLab
