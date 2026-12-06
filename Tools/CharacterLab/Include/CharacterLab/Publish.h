#pragma once

#include "CharacterLab/ImportSheet.h"
#include "CharacterLab/RigDocument.h"
#include "CharacterLab/RigFile.h"

#include "ProjectGenerator/Descriptor.h"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace AeProject {
  struct Catalog;
}

// Publica la pieza como versión nueva del catálogo.
namespace AeCharacterLab {
  inline constexpr int MAX_ATLAS_SIDE = 8192; // como una página del Character System
  inline constexpr int MAX_SKIPPED_VERSIONS = 64; // versiones ocupadas que se saltan antes de rendirse

  // Slot publicado con sus piezas y reserva.
  struct SlotChange {
    std::string slot;
    std::vector<std::string> accepts; // en el orden en que se ofrecen
    std::string fallback; // reserva de un slot obligatorio
    std::optional<bool> required; // obligatorio u opcional, volverlo obligatorio es MAJOR

    bool operator==(const SlotChange &) const = default;
  };

  // Entrada nueva en una lista del manifiesto.
  struct ManifestEntry {
    std::string list; // «clipTemplates» o «rigTemplates»
    std::string file; // relativo a la carpeta de la versión

    bool operator==(const ManifestEntry &) const = default;
  };

  // Lo que se va a publicar, visible antes de escribir.
  struct PublishPlan {
    std::string project; // ID del juego cuyo descriptor cambia
    std::string descriptorSha256; // huella al preparar para detectar conflictos
    AeProject::CharacterCatalogRef from; // la versión de partida, a la que apunta el descriptor
    AeProject::CharacterCatalogRef to; // versión nueva, MINOR o PATCH mayor
    std::string owner; // carpeta del catálogo en Characters/ y en Textures/
    std::string part; // partId
    std::string page; // pageId del atlas de la pieza
    std::string texture; // clave de la página, relativa a Content/Textures/
    int width = 0; // tamaño del atlas
    int height = 0;
    std::string pageSha256;
    std::size_t regions = 0; // regiones de la pieza
    std::size_t blocks = 0; // dibujos distintos en el atlas
    std::vector<std::string> skipped; // versiones ajenas que no se tocan
    bool resumed = false; // ya instalada con estos bytes, se aprovecha
    std::string pageBytes; // PNG del atlas
    std::string partBytes; // registro de la pieza con los rectángulos del atlas
    std::string manifestBytes; // manifiesto de la versión nueva
    std::string migrationBytes; // migración identidad para las apariencias
    std::string definition; // definitionId que cambia
    std::string definitionFile; // registro como lo cita el manifiesto
    std::string definitionBytes; // registro nuevo con los slots cambiados
    std::vector<SlotChange> slots; // los slots que cambian, para el resumen
    bool edit = false; // sustituye la pieza con el mismo partId
    bool patch = false; // PATCH si conserva el contrato, si no MINOR
    std::string partFile; // registro de la pieza editada
    std::vector<std::string> added; // variantes y canales que la edición añade, para el resumen
    std::vector<std::string> copied; // archivos que pasan a la versión nueva
    std::vector<std::string> created; // los nuevos, relativos a Content/
    std::string rig; // rigId que se publica
    std::string rigFile; // archivo como lo cita rigs2d
    std::string rigBytes; // el rig tal como lo escribe CharacterLab
    bool rigEdit = false; // sustituye el rig con el mismo rigId
    std::vector<std::string> users; // definiciones que usan el rig
    std::string rigTemplate; // templateId que se publica
    std::string templateFile; // archivo como lo cita rigTemplates
    std::string templateBytes; // la plantilla tal como la escribe CharacterLab
    std::string appliedTemplate; // plantilla que se aplica a la definición
    std::string appliedRig; // rig derivado de la definición
    // Archivos de un rig con sus clips y piezas.
    std::vector<CatalogFile> files;
    std::vector<std::string> newClips; // clips nuevos en clips2d
    std::vector<std::string> notes; // qué clips y qué piezas cambian, para el resumen
    // Plantillas y piezas que gana el manifiesto.
    std::vector<ManifestEntry> listed; // lo que el manifiesto gana en sus listas
    std::string clipTemplate; // la plantilla de clip que nace
    std::string copiedTemplate; // la plantilla que llega de un paquete
    std::string package; // paquete de origen de la plantilla o pieza
    std::string imports; // lista imports resultante en JSON
    std::string imported; // pieza importada disponible para los slots
    std::string movedImport; // alias que cambia de versión
    std::string newDefinition; // definición nueva de una familia
    std::size_t clipTemplates = 0; // plantillas de clip que nacen
  };

  std::string NextVersion(std::string_view version, int step = 1); // "1.0.0" da "1.1.0"
  std::string NextPatch(std::string_view version, int step = 1); // "1.2.0" da "1.2.1"

  // Región de la pieza para cada cuadro.
  struct PoseChange {
    std::string fragment;
    std::string action;
    CharacterView view = CharacterView::S;
    std::vector<std::string> regions; // una por cuadro, vacío deja de dibujarse

    bool operator==(const PoseChange &) const = default;
  };

  // Punto de unión de una región con otro socket.
  struct EndChange {
    std::string region;
    std::string socket;
    std::optional<CharacterPoint> point; // vacío quita la unión

    bool operator==(const EndChange &) const = default;
  };

  // Cambios a una pieza publicada, solo añadidos.
  struct PartChange {
    std::vector<std::string> variants; // nuevas, detrás de las publicadas
    std::vector<std::string> channels; // nuevos
    std::optional<bool> visibilityEditable; // vacío deja como está
    std::map<std::string, std::string> fragmentChannels; // canal de tinte de cada fragmento
    // Pieza sobre el rig como PATCH, validada entera.
    std::map<std::string, std::string> fragmentSockets; // fragmentId y el socket del rig donde va su pivote
    std::map<std::string, std::string> fragmentLayers; // fragmentId y la capa del rig donde se dibuja
    std::optional<std::vector<std::string>> hides; // capas de otras piezas que tapa
    std::vector<PoseChange> poses;
    std::vector<EndChange> ends;
    // Proyección del dibujo, comprobada en cada definición.
    std::optional<std::string> projection;

    bool Empty() const; // no pide ningún cambio
  };
  std::filesystem::path PublishFolder(const std::filesystem::path &root, std::string_view project); // .ae-characterlab/<ID>/publish

  // Prepara la publicación sin escribir nada.
  std::optional<PublishPlan> PlanPublish(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                         const ImportSheet &sheet, std::vector<std::string> &problems);
  // Igual para una definición con otros slots.
  std::optional<PublishPlan> PlanDefinitionPublish(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                                   std::string_view definition, const std::vector<SlotChange> &slots, std::vector<std::string> &problems);
  // Crea otra definición de una familia como MINOR.
  std::optional<PublishPlan> PlanDefinitionCreate(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                                  std::string_view definition, std::string_view family, std::string_view rig, const std::vector<SlotChange> &slots,
                                                  std::vector<std::string> &problems);
  // Edita una pieza publicada como PATCH o MINOR.
  std::optional<PublishPlan> PlanPartEdit(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                          std::string_view part, const PartChange &change, std::vector<std::string> &problems);
  // Publica un rig como MINOR o PATCH según el cambio.
  std::optional<PublishPlan> PlanRigPublish(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                            const RigDraft &rig, std::vector<std::string> &problems);
  // Guarda un rig como plantilla en una MINOR.
  std::optional<PublishPlan> PlanTemplatePublish(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                                 const RigDraft &rig, std::string_view templateId, std::vector<std::string> &problems,
                                                 const std::vector<CharacterSource2D> &sources = {});
  // Aplica una plantilla a una definición compatible.
  std::optional<PublishPlan> PlanTemplateApply(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                               std::string_view templateId, std::string_view definition, std::string_view rigId, std::vector<std::string> &problems);

  // Guarda una acción como plantilla de clip en una MINOR.
  std::optional<PublishPlan> PlanClipTemplatePublish(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                                     const RigDraft &rig, const CharacterClip2D &clip, std::string_view action, std::string_view templateId,
                                                     std::vector<std::string> &problems, const std::vector<CharacterSource2D> &sources = {});

  // Varias plantillas de clip de un rig en una versión.
  struct ClipTemplateRequest {
    std::string action;
    std::string templateId;
  };
  std::optional<PublishPlan> PlanClipTemplatesPublish(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                                      const RigDraft &rig, const std::vector<ClipTemplateRequest> &requests, const std::vector<CharacterClip2D> &clips,
                                                      std::vector<std::string> &problems, const std::vector<CharacterSource2D> &sources = {});

  // Paquete compartido y su catálogo si valida.
  struct SharedPackage {
    AeProject::CharacterCatalogRef reference;
    std::shared_ptr<const CharacterCatalog2D> catalog; // vacío si no valida
    std::vector<std::string> problems;
  };
  // Paquetes compartidos en su versión más alta.
  std::vector<SharedPackage> SharedPackages(const std::filesystem::path &root);

  enum class TemplateKind { Rig, Clip };
  // Copia una plantilla de un paquete al proyecto.
  std::optional<PublishPlan> PlanTemplateCopy(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                              const AeProject::CharacterCatalogRef &package, TemplateKind kind, std::string_view templateId,
                                              std::vector<std::string> &problems);
  // Importa una pieza de un paquete compartido, como MINOR.
  std::optional<PublishPlan> PlanPartImport(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                            const AeProject::CharacterCatalogRef &package, std::string_view alias, std::string_view part,
                                            std::vector<std::string> &problems);
  // Sube la versión de un paquete importado, como MINOR.
  std::optional<PublishPlan> PlanImportUpdate(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                              const AeProject::CharacterCatalogRef &package, std::vector<std::string> &problems);

  // Paquete por publicar con piezas y plantillas.
  struct PackagePlan {
    std::string project; // el juego de cuyo catálogo salen
    AeProject::CharacterCatalogRef from; // la versión del proyecto de la que se copian
    AeProject::CharacterCatalogRef to; // ruta del paquete en Characters
    std::string owner; // su carpeta en Characters/ y en Textures/
    std::vector<std::string> parts;
    std::vector<std::string> rigTemplates;
    std::vector<std::string> clipTemplates;
    std::vector<std::string> clips; // clips que viajan con las plantillas
    std::vector<CatalogFile> files; // sus archivos, relativos a Content/, con sus bytes
  };
  // Prepara el paquete con piezas y plantillas propias.
  std::optional<PackagePlan> PlanPackage(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                         std::string_view packageId, std::string_view owner, const std::vector<std::string> &parts,
                                         const std::vector<std::string> &rigTemplates, const std::vector<std::string> &clipTemplates, std::vector<std::string> &problems);
  struct PublishResult;
  // Publica el paquete sin cambiar descriptores.
  PublishResult PublishPackage(const std::filesystem::path &root, const PackagePlan &plan);

  struct PublishResult {
    bool ok = false;
    bool installed = false; // versión instalada aunque el descriptor no cambie
    bool retry = false; // conflicto, preparar de nuevo y repetir
    std::string message; // causa del fallo, vacía si salió bien
  };

  // Pasos de Publish para simular cortes.
  enum class PublishStep { Staged, Installed, Prepared };
  using PublishHook = std::function<void(PublishStep)>;

  // Escribe, valida e instala la versión y actualiza el descriptor.
  PublishResult Publish(const std::filesystem::path &root, const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook = {});
} // namespace AeCharacterLab
