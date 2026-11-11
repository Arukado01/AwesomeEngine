#include "Scene/Menu/MenuLayout.h"
#include "TestSupport.h"

#include <cmath>

namespace {
  const sf::Vector2f WINDOW(800.f, 800.f); // tamaño de diseño de Content/Config.json

  bool Finite(sf::Vector2f point) { return std::isfinite(point.x) && std::isfinite(point.y); }

  // Cada botón queda dentro de la tarjeta, con al menos CARD_PADDING de margen.
  bool InsideCard(const Menu::ButtonGrid &grid) {
    for (const sf::Vector2f center : grid.centers) {
      const sf::Vector2f low = center - grid.buttonSize / 2.f - sf::Vector2f(Menu::CARD_PADDING, Menu::CARD_PADDING);
      const sf::Vector2f high = center + grid.buttonSize / 2.f + sf::Vector2f(Menu::CARD_PADDING, Menu::CARD_PADDING);
      const sf::Vector2f cardEnd = grid.card.position + grid.card.size;
      if (low.x < grid.card.position.x - 0.01f || low.y < grid.card.position.y - 0.01f || high.x > cardEnd.x + 0.01f ||
          high.y > cardEnd.y + 0.01f) {
        return false;
      }
    }
    return true;
  }
} // namespace

int main() {
  // Sin juegos: rejilla vacía, sin columnas ni divisiones entre cero.
  const Menu::ButtonGrid empty = Menu::LayoutButtons(0, WINDOW);
  EXPECT_TRUE(empty.centers.empty());
  EXPECT_TRUE(empty.buttonSize == sf::Vector2f() && empty.card.size == sf::Vector2f());

  // Un juego: una sola columna centrada; es el punto que pulsa el arnés de GEN-01.
  const Menu::ButtonGrid one = Menu::LayoutButtons(1, WINDOW);
  EXPECT_TRUE(one.centers.size() == 1);
  if (one.centers.size() == 1) {
    EXPECT_NEAR(one.centers[0].x, 400.0, 0.01);
    EXPECT_NEAR(one.centers[0].y, 432.0, 0.01);
  }
  EXPECT_TRUE(InsideCard(one));

  // Ocho juegos (menú de la línea base F2B): dos columnas y cuatro filas; Runner, el quinto, en (213.3, 510.2).
  const Menu::ButtonGrid eight = Menu::LayoutButtons(8, WINDOW);
  EXPECT_TRUE(eight.centers.size() == 8);
  if (eight.centers.size() == 8) {
    EXPECT_NEAR(eight.buttonSize.x, 320.0, 0.01);
    EXPECT_NEAR(eight.buttonSize.y, 142.222, 0.01);
    EXPECT_NEAR(eight.centers[4].x, 213.333, 0.01);
    EXPECT_NEAR(eight.centers[4].y, 510.222, 0.01);
    EXPECT_NEAR(eight.centers[1].x - eight.centers[0].x, 373.333, 0.01); // misma fila, columna siguiente
    EXPECT_NEAR(eight.card.position.x, eight.centers[0].x - eight.buttonSize.x / 2 - Menu::CARD_PADDING, 0.01);
  }
  EXPECT_TRUE(InsideCard(eight));

  // Nueve juegos: una quinta fila con el último botón en la primera columna.
  const Menu::ButtonGrid nine = Menu::LayoutButtons(9, WINDOW);
  EXPECT_TRUE(nine.centers.size() == 9);
  if (nine.centers.size() == 9) {
    EXPECT_NEAR(nine.centers[8].x, nine.centers[0].x, 0.01);
    EXPECT_TRUE(nine.centers[8].y > nine.centers[6].y);
  }

  // De 1 a 20 juegos y con otra ventana: todo finito, dentro de la ventana y bajo el encabezado.
  for (std::size_t count = 1; count <= 20; ++count) {
    for (const sf::Vector2f window : {WINDOW, sf::Vector2f(1280.f, 720.f)}) {
      const Menu::ButtonGrid grid = Menu::LayoutButtons(count, window);
      bool valid = grid.centers.size() == count && Finite(grid.buttonSize) && InsideCard(grid);
      for (const sf::Vector2f center : grid.centers) {
        valid = valid && Finite(center) && center.x > 0 && center.x < window.x &&
                center.y > window.y * Menu::MENU_HEADER_HEIGHT_RATIO && center.y < window.y;
      }
      EXPECT_TRUE(valid);
    }
  }
  return TestSupport::Result();
}
