#include "Navigation/HexGrid.h"
#include "TestSupport.h"

#include <array>
#include <set>

using HexGrid::Hex;

int main() {
  // Distancia cúbica nula, simétrica y correcta.
  {
    EXPECT_TRUE(HexGrid::Distance({0, 0}, {0, 0}) == 0);
    EXPECT_TRUE(HexGrid::Distance({0, 0}, {3, -1}) == 3);
    EXPECT_TRUE(HexGrid::Distance({2, -5}, {-1, 4}) == 9);
    EXPECT_TRUE(HexGrid::Distance({-1, 4}, {2, -5}) == 9);
  }

  // Vecinos en orden histórico, distintos y a un paso.
  {
    const Hex center{2, -1};
    const std::array<Hex, 6> expected = {{{3, -1}, {3, -2}, {2, -2}, {1, -1}, {1, 0}, {2, 0}}};
    const auto neighbors = HexGrid::Neighbors(center);
    EXPECT_TRUE(neighbors == expected);
    EXPECT_TRUE(std::set<Hex>(neighbors.begin(), neighbors.end()).size() == 6);
    for (const Hex neighbor : neighbors) {
      EXPECT_TRUE(HexGrid::Distance(center, neighbor) == 1);
    }
  }

  // Un giro pasa a la siguiente dirección.
  for (std::size_t i = 0; i < HexGrid::Directions.size(); ++i) {
    EXPECT_TRUE(HexGrid::Rotate(HexGrid::Directions[i], 1) == HexGrid::Directions[(i + 1) % 6]);
  }

  // Seis giros vuelven al inicio sin cambiar la distancia.
  for (const Hex hex : {Hex{0, 0}, Hex{3, -1}, Hex{-2, 5}}) {
    EXPECT_TRUE(HexGrid::Rotate(hex, 6) == hex);
    EXPECT_TRUE(HexGrid::Rotate(hex, -1) == HexGrid::Rotate(hex, 5));
    EXPECT_TRUE(HexGrid::Rotate(HexGrid::Rotate(hex, 2), -2) == hex);
    EXPECT_TRUE(HexGrid::Distance({0, 0}, HexGrid::Rotate(hex, 1)) == HexGrid::Distance({0, 0}, hex));
  }

  // El giro continuo coincide con el de casillas.
  for (int turns = -7; turns <= 7; ++turns) {
    const Hex hex = HexGrid::Rotate(Hex{3, -1}, turns);
    const sf::Vector2f point = HexGrid::Rotate(sf::Vector2f{3.f, -1.f}, turns);
    EXPECT_NEAR(point.x, hex.q, 1e-6);
    EXPECT_NEAR(point.y, hex.r, 1e-6);
  }

  // Orden por q y luego r para desempatar.
  {
    EXPECT_TRUE((Hex{-1, 5} < Hex{0, -3}));
    EXPECT_TRUE((Hex{0, -3} < Hex{0, 1}));
  }

  return TestSupport::Result();
}
