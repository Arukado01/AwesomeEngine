#pragma once
#include <SFML/System/Vector2.hpp>

#include <array>
#include <compare>

// Geometría de hexágonos en coordenadas axiales (q, r) con las convenciones del Plaguefront histórico.
namespace HexGrid {
  // Casilla axial; se ordena por q y luego por r, que es el desempate estable de las búsquedas.
  struct Hex {
    int q = 0;
    int r = 0;

    auto operator<=>(const Hex &) const = default;
  };

  // Los seis vecinos en el orden histórico: ese orden decide qué ruta gana en un empate.
  inline constexpr std::array<Hex, 6> Directions = {{{1, 0}, {1, -1}, {0, -1}, {-1, 0}, {-1, 1}, {0, 1}}};

  int Distance(Hex a, Hex b); // número de pasos entre dos casillas
  std::array<Hex, 6> Neighbors(Hex hex); // vecinos en el orden de Directions
  Hex Rotate(Hex hex, int turns); // gira 60° por paso alrededor del origen; seis pasos vuelven al inicio
  sf::Vector2f Rotate(sf::Vector2f axial, int turns); // el mismo giro para posiciones continuas (q, r)
} // namespace HexGrid
