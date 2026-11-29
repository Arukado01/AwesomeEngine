#pragma once
#include <SFML/System/Vector2.hpp>

#include <array>
#include <compare>

// Geometría de hexágonos en coordenadas axiales.
namespace HexGrid {
  // Casilla axial, ordenada por q y luego r.
  struct Hex {
    int q = 0;
    int r = 0;

    auto operator<=>(const Hex &) const = default;
  };

  // Los seis vecinos en el orden que decide los empates.
  inline constexpr std::array<Hex, 6> Directions = {{{1, 0}, {1, -1}, {0, -1}, {-1, 0}, {-1, 1}, {0, 1}}};

  int Distance(Hex a, Hex b); // número de pasos entre dos casillas
  std::array<Hex, 6> Neighbors(Hex hex); // vecinos en el orden de Directions
  Hex Rotate(Hex hex, int turns); // gira 60° por paso
  sf::Vector2f Rotate(sf::Vector2f axial, int turns); // el mismo giro para posiciones continuas (q, r)
} // namespace HexGrid
