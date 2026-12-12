#pragma once

#include "Graphics/Characters/CharacterSprite2D.h"

#include <SFML/System/Vector2.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// Inspeccionar un actor: dónde quedan sus sockets y cada fragmento con los pies en un punto del mundo.
namespace AeCharacterLab {
  struct SocketSpot {
    std::string socket;
    sf::Vector2f position; // en el mundo, ya con el espejo de la vista
  };

  struct FragmentSpot {
    std::string part;
    std::string fragment;
    std::string layer;
    std::size_t depth = 0; // posición de su capa, de atrás adelante
    CharacterRect rect; // región de su página
    sf::Vector2f corner; // esquina superior izquierda en el mundo
    bool flipped = false; // dibujado reflejado
  };

  struct Inspection {
    sf::Vector2f feet;
    std::optional<CharacterViewSource> source; // de qué vista autorada sale la pedida
    std::vector<SocketSpot> sockets; // en el orden del rig
    std::vector<FragmentSpot> fragments; // de atrás adelante, como se dibujan
  };

  // Lo que el actor dibuja ahora, trasladado para que sus pies caigan en feet: la cuenta (pies + socket − raíz − pivote).
  Inspection Inspect(const CharacterSprite2D &sprite, const CharacterRig2D &rig, sf::Vector2f feet);
} // namespace AeCharacterLab
