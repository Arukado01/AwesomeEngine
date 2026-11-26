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

// Rigs en edición en disco (5D.2): un borrador por rigId, en la raíz y fuera de Content/, y su comprobación en un catálogo candidato.
namespace AeCharacterLab {
  // Carpeta de los rigs en edición de un proyecto: <raíz>/Games/Projects/.ae-characterlab/<ID>/rigs/.
  std::filesystem::path RigsFolder(const std::filesystem::path &root, std::string_view project);
  // Carpeta del candidato de un rig: <raíz>/Games/Projects/.ae-characterlab/<ID>/rig-preview/; se rehace en cada comprobación.
  std::filesystem::path RigPreviewFolder(const std::filesystem::path &root, std::string_view project);
  // Un ID local que Windows deja usar como nombre de archivo: «con.v1» no lo es.
  bool ValidRigFileName(std::string_view id, std::string &problem);
  std::vector<std::string> ListRigDrafts(const std::filesystem::path &folder); // los rigIds, sin «.json», ordenados
  std::string SaveRigDraft(const std::filesystem::path &folder, const RigDraft &rig); // atómico; vacío si salió bien
  std::optional<RigDraft> LoadRigDraft(const std::filesystem::path &folder, std::string_view id, std::string &problem);
  // El JSON publicado de un rig: el archivo de rigs2d que lo declara, relativo a la carpeta de su versión, y su contenido.
  std::optional<nlohmann::ordered_json> PublishedRig(const std::filesystem::path &content, const AeProject::CharacterCatalogRef &catalog, std::string_view id,
                                          std::string &file, std::string &problem);
  // Lo mismo con una plantilla de rigTemplates (5D.4), por su templateId.
  std::optional<nlohmann::ordered_json> PublishedTemplate(const std::filesystem::path &content, const AeProject::CharacterCatalogRef &catalog, std::string_view id,
                                               std::string &file, std::string &problem);

  // El rig en edición dentro de un catálogo candidato, validado entero por el Character System.
  struct RigCheck {
    std::shared_ptr<const CharacterCatalog2D> catalog; // vacío si no valida
    std::vector<std::string> problems; // de la preparación o del Character System, una línea por problema
    std::filesystem::path content; // carpeta Content/ del candidato
  };
  // Copia los catálogos de la raíz en folder, pone el rig en la versión del proyecto (sustituye al publicado o se añade a rigs2d) y la carga.
  RigCheck CheckRig(const std::filesystem::path &root, const AeProject::CharacterCatalogRef &reference, const RigDraft &rig, const std::filesystem::path &folder);
} // namespace AeCharacterLab
