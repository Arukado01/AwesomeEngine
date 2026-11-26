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

  // Un archivo de una versión del catálogo que una publicación crea o sustituye.
  struct CatalogFile {
    std::string path; // relativo a la carpeta de la versión, como lo cita el manifiesto
    std::string bytes;
    bool replaces = false; // sustituye al que ya había con esa ruta

    bool operator==(const CatalogFile &) const = default;
  };

  // Lo que cambia en el catálogo al publicar un rig en edición (5E.2, 04 §13.1): su archivo, los clips nuevos o cambiados y las piezas, cuyos
  // dibujos siguen a los cuadros de cada clip. Lo usan igual la comprobación y la publicación.
  struct RigChanges {
    std::string rigFile; // relativo a la carpeta de la versión
    bool rigEdit = false; // sustituye al publicado con su rigId
    std::vector<CatalogFile> files; // clips y piezas
    std::vector<std::string> newClips; // los archivos que el manifiesto gana en clips2d
    std::vector<std::string> reframed; // los clips publicados que cambian de número de cuadros
    std::vector<std::string> notes; // qué clips y qué piezas cambian, para el resumen
  };
  // versionFolder es la carpeta de la versión de partida y manifest, su manifiesto. Vacío y la causa si el rig o un clip nuevo chocan con un
  // archivo que ya está. Una pieza admitida por una definición que usa el rig gana los cuadros de una acción nueva con su dibujo de reposo
  // (pose sostenida, 04 §13.1), y si un clip cambia de cuadros, cada cuadro sigue al que dice RigDraft::frameSources.
  std::optional<RigChanges> PlanRigChanges(const std::filesystem::path &versionFolder, const nlohmann::ordered_json &manifest, const RigDraft &rig, std::string &problem);

  // El rig en edición dentro de un catálogo candidato, validado entero por el Character System.
  struct RigCheck {
    std::shared_ptr<const CharacterCatalog2D> catalog; // vacío si no valida
    std::vector<std::string> problems; // de la preparación o del Character System, una línea por problema
    std::filesystem::path content; // carpeta Content/ del candidato
    std::vector<std::string> notes; // los clips y las piezas que cambian con el rig (5E.2)
  };
  // Copia los catálogos de la raíz en folder, pone el rig en la versión del proyecto (sustituye al publicado o se añade a rigs2d) y la carga.
  RigCheck CheckRig(const std::filesystem::path &root, const AeProject::CharacterCatalogRef &reference, const RigDraft &rig, const std::filesystem::path &folder);
} // namespace AeCharacterLab
