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

// Publicar la pieza de la mesa (Docs 04 §6.3, 5B.4): una versión nueva e inmutable del catálogo del proyecto, validada entera por el
// Character System, y el descriptor del juego apuntando a ella con el protocolo de escritores de 05 §6.
namespace AeCharacterLab {
  inline constexpr int MAX_ATLAS_SIDE = 8192; // como una página del Character System
  inline constexpr int MAX_SKIPPED_VERSIONS = 64; // versiones ocupadas que se saltan antes de rendirse

  // Un slot de una definición tal como queda al publicarla (5C.1): las piezas que admite y su reserva. Aceptar piezas es MINOR (04 §6.3).
  struct SlotChange {
    std::string slot;
    std::vector<std::string> accepts; // en el orden en que se ofrecen
    std::string fallback; // reserva de un slot obligatorio; vacío: la que tenga
    std::optional<bool> required; // adjunto obligatorio u opcional (04 §12.1, 5D.3); vacío: como está. Volverlo obligatorio es MAJOR

    bool operator==(const SlotChange &) const = default;
  };

  // Una entrada que el manifiesto gana en una de sus listas (5E.3): una plantilla de clip que nace o una plantilla traída de un paquete.
  struct ManifestEntry {
    std::string list; // «clipTemplates» o «rigTemplates»
    std::string file; // relativo a la carpeta de la versión

    bool operator==(const ManifestEntry &) const = default;
  };

  // Lo que se va a publicar, una pieza nueva (5B.4) o una definición con otros slots (5C.1): se enseña antes y Publish lo escribe tal cual.
  struct PublishPlan {
    std::string project; // ID del juego cuyo descriptor cambia
    std::string descriptorSha256; // huella de todos sus bytes al preparar: si cambian antes de terminar, es un conflicto
    AeProject::CharacterCatalogRef from; // la versión de partida, a la que apunta el descriptor
    AeProject::CharacterCatalogRef to; // la nueva: la misma MAJOR y una MINOR mayor, o un PATCH mayor si patch
    std::string owner; // carpeta del catálogo en Characters/ y en Textures/
    std::string part; // partId
    std::string page; // pageId del atlas de la pieza
    std::string texture; // clave de la página, relativa a Content/Textures/
    int width = 0; // tamaño del atlas
    int height = 0;
    std::string pageSha256;
    std::size_t regions = 0; // regiones de la pieza
    std::size_t blocks = 0; // dibujos distintos en el atlas: dos regiones iguales comparten el suyo
    std::vector<std::string> skipped; // versiones que ya están en Content/ con otro contenido: no se tocan
    bool resumed = false; // la versión ya está en Content/ con estos mismos bytes, de un intento anterior: se aprovecha
    std::string pageBytes; // PNG del atlas
    std::string partBytes; // registro de la pieza con los rectángulos del atlas
    std::string manifestBytes; // manifiesto de la versión nueva
    std::string migrationBytes; // paso identidad desde la versión de partida: las apariencias guardadas se pueden migrar
    std::string definition; // definitionId que cambia; vacío al publicar una pieza
    std::string definitionFile; // su registro, relativo a la carpeta de la versión, como lo cita el manifiesto
    std::string definitionBytes; // el registro nuevo: los slots cambiados y lo demás tal cual
    std::vector<SlotChange> slots; // los slots que cambian, para el resumen
    bool edit = false; // sustituye una pieza publicada con el mismo partId (5C.3) en lugar de añadir una
    bool patch = false; // la versión nueva es PATCH: la edición conserva el contrato de la pieza; si no, MINOR
    std::string partFile; // registro de la pieza editada, relativo a la carpeta de la versión; vacío: parts/<partId>.json
    std::vector<std::string> added; // variantes y canales que la edición añade, para el resumen
    std::vector<std::string> copied; // archivos de la versión de partida que pasan a la nueva, relativos a Content/, ya en la nueva
    std::vector<std::string> created; // los nuevos, relativos a Content/
    std::string rig; // rigId que se publica (5D.2); vacío si no
    std::string rigFile; // su archivo, relativo a la carpeta de la versión, como lo cita rigs2d
    std::string rigBytes; // el rig tal como lo escribe CharacterLab
    bool rigEdit = false; // sustituye al rig publicado con el mismo rigId en lugar de añadir uno
    std::vector<std::string> users; // definiciones que usan el rig: el impacto, para el resumen
    std::string rigTemplate; // templateId que se publica (5D.4); vacío si no
    std::string templateFile; // su archivo, relativo a la carpeta de la versión, como lo cita rigTemplates
    std::string templateBytes; // la plantilla tal como la escribe CharacterLab
    std::string appliedTemplate; // plantilla que se aplica a `definition` (5D.4): pasa a `appliedRig`, que deriva de ella
    std::string appliedRig; // el rig derivado al que pasa la definición; si es nuevo, es también `rig`
    // Con un rig (5E.2): sus clips nuevos o cambiados y las piezas cuyos dibujos siguen a sus cuadros, cada archivo con sus bytes.
    std::vector<CatalogFile> files;
    std::vector<std::string> newClips; // los que el manifiesto gana en clips2d, relativos a la carpeta de la versión
    std::vector<std::string> notes; // qué clips y qué piezas cambian, para el resumen
    // Plantillas de clip y biblioteca (5E.3, 04 §13.2 y §14.2): una plantilla de clip que nace, una plantilla copiada de un paquete compartido
    // o una pieza que se importa de uno. Los archivos nuevos van en `files`.
    std::vector<ManifestEntry> listed; // lo que el manifiesto gana en sus listas
    std::string clipTemplate; // la plantilla de clip que nace
    std::string copiedTemplate; // la plantilla que llega de un paquete
    std::string package; // «catalogId@versión» del paquete del que llega la plantilla o la pieza
    std::string imports; // la lista imports del manifiesto tal como queda, en JSON; vacío: no cambia
    std::string imported; // «alias:pieza» que pasa a estar disponible para los slots
    std::string movedImport; // el alias cuya importación pasa a otra versión de su paquete
    std::string newDefinition; // la definición que nace (5E.4, 04 §11): otra variante de una familia, con su rig y sus slots
    std::size_t clipTemplates = 0; // cuántas plantillas de clip nacen (5E.5); clipTemplate es la primera
  };

  std::string NextVersion(std::string_view version, int step = 1); // "1.0.0" da "1.1.0"; vacía si no es una versión exacta
  std::string NextPatch(std::string_view version, int step = 1); // "1.2.0" da "1.2.1"; vacía si no es una versión exacta

  // Los dibujos de un fragmento en una acción y una vista, cuadro a cuadro (04 §18, 5D.3): cada cuadro elige una región de la pieza.
  struct PoseChange {
    std::string fragment;
    std::string action;
    CharacterView view = CharacterView::S;
    std::vector<std::string> regions; // una por cuadro; vacío: el fragmento deja de dibujarse en esa vista de la acción

    bool operator==(const PoseChange &) const = default;
  };

  // Una unión (04 §18, 5D.3): el punto de una región, en sus coordenadas como el pivote, que debe tocar otro socket del rig.
  struct EndChange {
    std::string region;
    std::string socket;
    std::optional<CharacterPoint> point; // vacío: la unión se quita

    bool operator==(const EndChange &) const = default;
  };

  // Lo que cambia la ficha de una pieza publicada (5C.3): solo se añade; quitar lo publicado es MAJOR, fuera de F5C.
  struct PartChange {
    std::vector<std::string> variants; // nuevas, detrás de las publicadas
    std::vector<std::string> channels; // nuevos
    std::optional<bool> visibilityEditable; // vacío: como está
    std::map<std::string, std::string> fragmentChannels; // fragmentId y su canal; vacío: sin tinte
    // La pieza sobre el rig (5D.3, 04 §12.1): no cambia su contrato, así que es PATCH; el Character System valida el resultado entero.
    std::map<std::string, std::string> fragmentSockets; // fragmentId y el socket del rig donde va su pivote
    std::map<std::string, std::string> fragmentLayers; // fragmentId y la capa del rig donde se dibuja
    std::optional<std::vector<std::string>> hides; // las capas de otras piezas que tapa; vacío: como está
    std::vector<PoseChange> poses;
    std::vector<EndChange> ends;
    // Para qué proyección está dibujada (5E.4, 04 §11.2): «topdown», «isometric» o «side-scroller»; un texto vacío deja de decirla. El arte
    // de una perspectiva no vale en un rig de otra, y el Character System lo comprueba en cada definición que la admite.
    std::optional<std::string> projection;

    bool Empty() const; // no pide ningún cambio
  };
  std::filesystem::path PublishFolder(const std::filesystem::path &root, std::string_view project); // .ae-characterlab/<ID>/publish

  // Prepara la publicación sin escribir nada: toma la huella del descriptor, que tiene que apuntar a from, y elige la primera versión
  // libre o ya instalada con los mismos bytes. Vacío y un problema por causa si no se puede.
  std::optional<PublishPlan> PlanPublish(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                         const ImportSheet &sheet, std::vector<std::string> &problems);
  // Lo mismo para una definición con otros slots (5C.1): su registro cambia solo en las piezas admitidas y la reserva de esos slots.
  std::optional<PublishPlan> PlanDefinitionPublish(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                                   std::string_view definition, const std::vector<SlotChange> &slots, std::vector<std::string> &problems);
  // Una definición nueva (5E.4, 04 §11): otra variante de una familia, con su rig y sus slots, cada uno con las piezas que admite y, si es
  // obligatorio, su reserva. Es MINOR, y el Character System valida antes su cobertura: cada pieza encaja en ese rig y es de su proyección.
  std::optional<PublishPlan> PlanDefinitionCreate(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                                  std::string_view definition, std::string_view family, std::string_view rig, const std::vector<SlotChange> &slots,
                                                  std::vector<std::string> &problems);
  // Y para los metadatos de una pieza publicada (5C.3): PATCH si conserva su contrato y MINOR si añade, validada entera antes de confirmar.
  std::optional<PublishPlan> PlanPartEdit(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                          std::string_view part, const PartChange &change, std::vector<std::string> &problems);
  // Y para un rig (5D.2, 04 §12.2): uno nuevo es MINOR; uno publicado, con el mismo rigId, es PATCH si solo cambia poses, rangos, órdenes o
  // alternativas, y MINOR si además añade sockets, capas, acciones o vistas. Quitar algo o cambiar la cabecera o el árbol es MAJOR, fuera de F5D.
  std::optional<PublishPlan> PlanRigPublish(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                            const RigDraft &rig, std::vector<std::string> &problems);
  // Guardar un rig como plantilla (5D.4, 04 §12.2): una MINOR que la cita en rigTemplates con su templateId. El rig no cambia, y una plantilla
  // publicada tampoco: otra plantilla lleva otro ID. sources son los archivos de los que salió, con su huella (R37); el panel no los pide.
  std::optional<PublishPlan> PlanTemplatePublish(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                                 const RigDraft &rig, std::string_view templateId, std::vector<std::string> &problems,
                                                 const std::vector<CharacterSource2D> &sources = {});
  // Aplicar una plantilla a una definición compatible (5D.4): la que no tiene rig, o cuyo rig tiene su misma revisión y escala. La definición
  // pasa a rigId, un rig nuevo que deriva de la plantilla, o uno del catálogo que ya deriva de ella. Es MINOR y su cobertura se valida entera.
  std::optional<PublishPlan> PlanTemplateApply(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                               std::string_view templateId, std::string_view definition, std::string_view rigId, std::vector<std::string> &problems);

  // Guardar una acción como plantilla de clip (5E.3, 04 §13.2): una MINOR que la cita en clipTemplates con su templateId. clip es el vigente
  // de la acción. Ni el rig ni el clip cambian, y una plantilla publicada tampoco: otra plantilla lleva otro ID.
  std::optional<PublishPlan> PlanClipTemplatePublish(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                                     const RigDraft &rig, const CharacterClip2D &clip, std::string_view action, std::string_view templateId,
                                                     std::vector<std::string> &problems, const std::vector<CharacterSource2D> &sources = {});

  // Varias acciones del mismo rig, cada una como plantilla de clip, en una sola versión (5E.5, 04 §19): la biblioteca de clips de un
  // personaje. clips lleva el clip vigente de cada acción, en el orden de requests.
  struct ClipTemplateRequest {
    std::string action;
    std::string templateId;
  };
  std::optional<PublishPlan> PlanClipTemplatesPublish(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                                      const RigDraft &rig, const std::vector<ClipTemplateRequest> &requests, const std::vector<CharacterClip2D> &clips,
                                                      std::vector<std::string> &problems, const std::vector<CharacterSource2D> &sources = {});

  // Un paquete compartido de la raíz (04 §14.2): su referencia y, si valida, su catálogo.
  struct SharedPackage {
    AeProject::CharacterCatalogRef reference;
    std::shared_ptr<const CharacterCatalog2D> catalog; // vacío si no valida
    std::vector<std::string> problems;
  };
  // Los paquetes compartidos de Content/Characters/, la versión más alta de cada uno, por catalogId.
  std::vector<SharedPackage> SharedPackages(const std::filesystem::path &root);

  enum class TemplateKind { Rig, Clip };
  // Insertar una plantilla de un paquete compartido (04 §14.2): se copia al catálogo del proyecto, con su procedencia, y de la copia se deriva.
  std::optional<PublishPlan> PlanTemplateCopy(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                              const AeProject::CharacterCatalogRef &package, TemplateKind kind, std::string_view templateId,
                                              std::vector<std::string> &problems);
  // Importar una pieza de un paquete compartido: el manifiesto declara el paquete con ese alias y la pieza entre lo que toma de él. Desde
  // entonces «alias:pieza» se puede admitir en los slots. Es MINOR.
  std::optional<PublishPlan> PlanPartImport(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                            const AeProject::CharacterCatalogRef &package, std::string_view alias, std::string_view part,
                                            std::vector<std::string> &problems);
  // Actualizar un paquete compartido (04 §14.2): la importación que ya declara el catálogo pasa a esa versión del paquete, que tiene que
  // seguir publicando lo que se toma de él. Es MINOR, y la versión de partida sigue legible con la del paquete que citaba.
  std::optional<PublishPlan> PlanImportUpdate(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                              const AeProject::CharacterCatalogRef &package, std::vector<std::string> &problems);

  // Un paquete compartido que se va a publicar con piezas y plantillas del catálogo del proyecto (04 §14.2).
  struct PackagePlan {
    std::string project; // el juego de cuyo catálogo salen
    AeProject::CharacterCatalogRef from; // la versión del proyecto de la que se copian
    AeProject::CharacterCatalogRef to; // el paquete: Characters/<dueño>/<versión>/catalog.json
    std::string owner; // su carpeta en Characters/ y en Textures/
    std::vector<std::string> parts;
    std::vector<std::string> rigTemplates;
    std::vector<std::string> clipTemplates;
    std::vector<std::string> clips; // los clips que nombran sus plantillas de rig: viajan con ellas
    std::vector<CatalogFile> files; // sus archivos, relativos a Content/, con sus bytes
  };
  // Lo prepara sin escribir nada. La primera versión es 1.0.0; con el paquete ya publicado, la MINOR siguiente a la más alta. Un paquete solo
  // lleva piezas propias del proyecto, con las páginas de sus dibujos, y plantillas, con los clips que nombran las de rig: ni definiciones ni rigs.
  std::optional<PackagePlan> PlanPackage(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                         std::string_view packageId, std::string_view owner, const std::vector<std::string> &parts,
                                         const std::vector<std::string> &rigTemplates, const std::vector<std::string> &clipTemplates, std::vector<std::string> &problems);
  struct PublishResult;
  // Lo escribe y lo valida fuera de Content/, y lo instala bajo el bloqueo de autoría sin pisar nada distinto. No cambia ningún descriptor: un
  // juego lo usa cuando lo importa.
  PublishResult PublishPackage(const std::filesystem::path &root, const PackagePlan &plan);

  struct PublishResult {
    bool ok = false;
    bool installed = false; // la versión nueva está en Content/, aunque el descriptor no haya cambiado
    bool retry = false; // conflicto: otro escritor cambió algo; se vuelve a preparar contra lo actual y se repite
    std::string message; // por qué no se publicó; vacío si salió bien
  };

  // Pasos de Publish, para que las pruebas simulen una interrupción o un escritor concurrente.
  enum class PublishStep { Staged, Installed, Prepared };
  using PublishHook = std::function<void(PublishStep)>;

  // Escribe y valida la versión fuera de Content/; la instala bajo el bloqueo de autoría sin pisar nada distinto; la relee con el
  // Character System y cambia solo characterCatalog en el descriptor, si nadie lo tocó desde el plan (04 §6.3 y 05 §6).
  PublishResult Publish(const std::filesystem::path &root, const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook = {});
} // namespace AeCharacterLab
