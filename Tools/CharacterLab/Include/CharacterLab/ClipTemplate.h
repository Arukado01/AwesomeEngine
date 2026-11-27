#pragma once

#include "CharacterLab/RigDocument.h"

#include "Graphics/Characters/CharacterCatalog2D.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Plantillas de clip (5E.3, Docs 04 §13.2): una acción de un rig, con su clip, las poses de sus sockets y su movimiento, guardada para
// derivarla en otro personaje compatible; y lo que hay que hacer en un rig para derivarla.
namespace AeCharacterLab {
  // La plantilla de una acción del rig en edición, como la publica clipTemplates: coloca todos los sockets del rig en cada vista que la acción
  // dibuja. clip es el vigente de esa acción. Vacío y la causa si el ID no vale, la acción no reproduce ese clip o no tiene ninguna vista.
  std::optional<nlohmann::ordered_json> ClipTemplateJson(const RigDraft &rig, const CharacterClip2D &clip, std::string_view action, std::string_view templateId,
                                                         const std::vector<CharacterSource2D> &sources, std::string &problem);
  std::optional<std::string> ClipTemplateBytes(const RigDraft &rig, const CharacterClip2D &clip, std::string_view action, std::string_view templateId,
                                               const std::vector<CharacterSource2D> &sources, std::string &problem);

  // Si un rig puede derivar una plantilla (04 §13.2): la misma revisión de rig, la misma escala y todos los sockets que la plantilla coloca.
  bool CanDeriveClip(const RigDraft &rig, const CharacterClipTemplate2D &source, std::string &problem);

  // Deriva la plantilla en el rig: nace el clip clipId, que la cita con el catálogo que la publica («catalogId@versión»), y la acción action
  // lo reproduce con las poses de la plantilla en cada vista que esta dibuja, medidas desde los pies. Un socket del rig que la plantilla no
  // coloca sigue a su padre con la separación que tiene en la pose de reposo del rig. Con su movimiento, si lo declara. Es un solo paso del
  // historial; si algo se niega, por ejemplo una articulación fuera de su rango, no cambia nada.
  bool DeriveClip(RigDocument &document, const CharacterClipTemplate2D &source, std::string_view catalogIdentity, std::string_view action, std::string_view clipId,
                  std::string &problem);
} // namespace AeCharacterLab
