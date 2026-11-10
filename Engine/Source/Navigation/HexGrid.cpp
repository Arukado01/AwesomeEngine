#include "Navigation/HexGrid.h"

#include <cstdlib>

namespace HexGrid {
  namespace {
    // Los giros negativos o de más de una vuelta se reducen a 0..5.
    int Normalize(int turns) { return (turns % 6 + 6) % 6; }
  } // namespace

  // Distancia cúbica: el tercer eje es s = -q - r.
  int Distance(Hex a, Hex b) {
    return (std::abs(a.q - b.q) + std::abs(a.r - b.r) + std::abs(a.q + a.r - b.q - b.r)) / 2;
  }

  std::array<Hex, 6> Neighbors(Hex hex) {
    std::array<Hex, 6> neighbors{};
    for (std::size_t i = 0; i < Directions.size(); ++i) {
      neighbors[i] = {hex.q + Directions[i].q, hex.r + Directions[i].r};
    }
    return neighbors;
  }

  Hex Rotate(Hex hex, int turns) {
    for (int step = Normalize(turns); step > 0; --step) {
      hex = {hex.q + hex.r, -hex.q}; // un paso de 60°, igual que RotateAxial de Plaguefront
    }
    return hex;
  }

  sf::Vector2f Rotate(sf::Vector2f axial, int turns) {
    for (int step = Normalize(turns); step > 0; --step) {
      axial = {axial.x + axial.y, -axial.x};
    }
    return axial;
  }
} // namespace HexGrid
