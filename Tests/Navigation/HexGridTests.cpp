#include "Navigation/HexGrid.h"
#include "TestSupport.h"

#include <array>
#include <set>

using HexGrid::Hex;

int main() {
  // 1. Distancia cúbica: cero consigo misma, simétrica y con el valor esperado.
  {
    EXPECT_TRUE(HexGrid::Distance({0, 0}, {0, 0}) == 0);
    EXPECT_TRUE(HexGrid::Distance({0, 0}, {3, -1}) == 3);
    EXPECT_TRUE(HexGrid::Distance({2, -5}, {-1, 4}) == 9);
    EXPECT_TRUE(HexGrid::Distance({-1, 4}, {2, -5}) == 9);
  }

  // 2. Vecinos en el orden histórico, todos distintos y a un paso.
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

  // 3. Un giro lleva cada dirección a la siguiente del orden histórico.
  for (std::size_t i = 0; i < HexGrid::Directions.size(); ++i) {
    EXPECT_TRUE(HexGrid::Rotate(HexGrid::Directions[i], 1) == HexGrid::Directions[(i + 1) % 6]);
  }

  // 4. Seis giros vuelven al inicio, los negativos van al revés y la distancia al origen no cambia.
  for (const Hex hex : {Hex{0, 0}, Hex{3, -1}, Hex{-2, 5}}) {
    EXPECT_TRUE(HexGrid::Rotate(hex, 6) == hex);
    EXPECT_TRUE(HexGrid::Rotate(hex, -1) == HexGrid::Rotate(hex, 5));
    EXPECT_TRUE(HexGrid::Rotate(HexGrid::Rotate(hex, 2), -2) == hex);
    EXPECT_TRUE(HexGrid::Distance({0, 0}, HexGrid::Rotate(hex, 1)) == HexGrid::Distance({0, 0}, hex));
  }

  // 5. El giro de posiciones continuas coincide con el de casillas.
  for (int turns = -7; turns <= 7; ++turns) {
    const Hex hex = HexGrid::Rotate(Hex{3, -1}, turns);
    const sf::Vector2f point = HexGrid::Rotate(sf::Vector2f{3.f, -1.f}, turns);
    EXPECT_NEAR(point.x, hex.q, 1e-6);
    EXPECT_NEAR(point.y, hex.r, 1e-6);
  }

  // 6. Las casillas se ordenan por q y luego por r: es el desempate de las búsquedas.
  {
    EXPECT_TRUE((Hex{-1, 5} < Hex{0, -3}));
    EXPECT_TRUE((Hex{0, -3} < Hex{0, 1}));
  }

  return TestSupport::Result();
}
