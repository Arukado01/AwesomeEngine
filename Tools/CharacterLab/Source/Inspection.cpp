#include "CharacterLab/Inspection.h"

namespace AeCharacterLab {
  Inspection Inspect(const CharacterSprite2D &sprite, const CharacterRig2D &rig, sf::Vector2f feet) {
    Inspection inspection;
    inspection.feet = feet;
    inspection.source = sprite.ResolvedView();
    // Todo se traslada igual: lo que el actor dibuja con sus pies donde estén, se ve con los pies en feet.
    const sf::Vector2f offset = feet - sprite.Feet();
    for (const CharacterSocket2D &socket : rig.sockets) {
      if (const std::optional<sf::Vector2f> point = sprite.Socket(socket.id)) {
        inspection.sockets.push_back({socket.id, *point + offset});
      }
    }
    for (const CharacterDrawFragment &fragment : sprite.Fragments()) {
      inspection.fragments.push_back({std::string(fragment.part), std::string(fragment.fragment), std::string(fragment.layer), fragment.depth, fragment.rect,
                                      fragment.position + offset, fragment.flipped});
    }
    return inspection;
  }
} // namespace AeCharacterLab
