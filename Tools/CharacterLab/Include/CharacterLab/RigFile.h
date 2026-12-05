#pragma once

#include "CharacterLab/RigDocument.h"

#include "Graphics/Characters/CharacterCatalog2D.h"
#include "ProjectGenerator/Descriptor.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Borradores de rig en disco y su comprobación.
namespace AeCharacterLab {
  // Carpeta rigs del proyecto.
  std::filesystem::path RigsFolder(const std::filesystem::path &root, std::string_view project);
  // Carpeta rig-preview, rehecha en cada comprobación.
  std::filesystem::path RigPreviewFolder(const std::filesystem::path &root, std::string_view project);
  // ID válido como nombre de archivo en Windows.
  bool ValidRigFileName(std::string_view id, std::string &problem);
  std::vector<std::string> ListRigDrafts(const std::filesystem::path &folder); // los rigIds, sin «.json», ordenados
  std::string SaveRigDraft(const std::filesystem::path &folder, const RigDraft &rig); // atómico, vacío si salió bien
  std::optional<RigDraft> LoadRigDraft(const std::filesystem::path &folder, std::string_view id, std::string &problem);
  // JSON publicado de un rig y su archivo.
  std::optional<nlohmann::ordered_json> PublishedRig(const std::filesystem::path &content, const AeProject::CharacterCatalogRef &catalog, std::string_view id,
                                          std::string &file, std::string &problem);
  // Lo mismo con una plantilla de rigTemplates, por su templateId.
  std::optional<nlohmann::ordered_json> PublishedTemplate(const std::filesystem::path &content, const AeProject::CharacterCatalogRef &catalog, std::string_view id,
                                               std::string &file, std::string &problem);

  // Rig en edición dentro de un catálogo candidato.
  struct RigCheck {
    std::shared_ptr<const CharacterCatalog2D> catalog; // vacío si no valida
    std::vector<std::string> problems; // una línea por problema
    std::filesystem::path content; // carpeta Content/ del candidato
  };
  // Valida el rig en una copia del catálogo.
  RigCheck CheckRig(const std::filesystem::path &root, const AeProject::CharacterCatalogRef &reference, const RigDraft &rig, const std::filesystem::path &folder);
} // namespace AeCharacterLab
