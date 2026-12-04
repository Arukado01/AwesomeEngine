#pragma once

#include "Graphics/Characters/CharacterSprite2D.h"
#include "Managers/AnimationManager.h"

#include <SFML/System/Vector2.hpp>

#include <nlohmann/json.hpp>

#include <string>
#include <string_view>

// La pose de referencia de 5C.5 (LAB-02): lo que dibuja un actor en una acción, una vista y un cuadro, con los pies en el origen.
// La escena del juego y la vista previa de CharacterLab la escriben igual, para compararlas.
inline nlohmann::json ReferencePose(CharacterSprite2D &sprite, AnimationManager &animations, AnimationGroup group, std::string_view action, CharacterView view,
                                    int frame) {
  const CharacterCatalog2D &catalog = sprite.Catalog();
  const CharacterRig2D *rig = catalog.RigOf(sprite.Appearance().definition);
  const CharacterClip2D *clip = rig != nullptr ? catalog.ClipOf(*rig, action) : nullptr;
  if (clip == nullptr || !sprite.SetAction(action) || !sprite.Restart()) {
    return nullptr;
  }
  sprite.SetView(view);
  sprite.SetFeet(sf::Vector2f(0.f, 0.f));
  animations.AdvanceGroup(group, (static_cast<float>(frame) + 0.5f) / clip->fps); // a mitad del cuadro pedido
  nlohmann::json pose = nlohmann::json::array();
  for (const CharacterDrawFragment &fragment : sprite.Fragments()) {
    pose.push_back({{"part", std::string(fragment.part)},
                    {"fragment", std::string(fragment.fragment)},
                    {"layer", std::string(fragment.layer)},
                    {"page", catalog.Pages()[fragment.page].texture},
                    {"rect", {fragment.rect.left, fragment.rect.top, fragment.rect.width, fragment.rect.height}},
                    {"at", {fragment.position.x, fragment.position.y}},
                    {"flipped", fragment.flipped},
                    {"color", {fragment.color.r, fragment.color.g, fragment.color.b, fragment.color.a}}});
  }
  return {{"action", std::string(action)}, {"view", std::string(CharacterViewName(view))}, {"frame", sprite.Frame()}, {"fragments", pose}};
}
