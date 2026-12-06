#pragma once

#include "CharacterLab/RigDocument.h"

#include "Graphics/Characters/CharacterCatalog2D.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Plantillas de clip para reutilizar acciones.
namespace AeCharacterLab {
  // JSON de plantilla de una acción, o vacío con causa.
  std::optional<nlohmann::ordered_json> ClipTemplateJson(const RigDraft &rig, const CharacterClip2D &clip, std::string_view action, std::string_view templateId,
                                                         const std::vector<CharacterSource2D> &sources, std::string &problem);
  std::optional<std::string> ClipTemplateBytes(const RigDraft &rig, const CharacterClip2D &clip, std::string_view action, std::string_view templateId,
                                               const std::vector<CharacterSource2D> &sources, std::string &problem);

  // Si el rig puede derivar la plantilla.
  bool CanDeriveClip(const RigDraft &rig, const CharacterClipTemplate2D &source, std::string &problem);

  // Deriva la plantilla en el rig en un solo paso.
  bool DeriveClip(RigDocument &document, const CharacterClipTemplate2D &source, std::string_view catalogIdentity, std::string_view action, std::string_view clipId,
                  std::string &problem);
} // namespace AeCharacterLab
