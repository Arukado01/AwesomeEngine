#include "Scene/Menu/MenuLayout.h"

#include <algorithm>

namespace Menu {
  ButtonGrid LayoutButtons(std::size_t count, sf::Vector2f windowSize) {
    ButtonGrid grid;
    if (count == 0) {
      return grid; // sin juegos no hay columnas: calcularlas dividiría entre cero
    }

    const int total = static_cast<int>(count);
    const int cols = std::min(BUTTONS_PER_ROW, total);
    const int rows = (total + cols - 1) / cols;

    // La rejilla ocupa la franja entre el encabezado y el pie.
    const float top = windowSize.y * MENU_HEADER_HEIGHT_RATIO;
    const float availableHeight = windowSize.y * (1.f - MENU_HEADER_HEIGHT_RATIO - MENU_FOOTER_HEIGHT_RATIO);

    const sf::Vector2f size(windowSize.x / (cols + BUTTONS_PADDING_RATIO), availableHeight / (rows + BUTTONS_PADDING_RATIO));
    const sf::Vector2f spacing(size.x * BUTTONS_PADDING_RATIO / (cols + 1), size.y * BUTTONS_PADDING_RATIO / (rows + 1));
    const sf::Vector2f start(spacing.x + size.x / 2.f, top + spacing.y + size.y / 2.f);
    const sf::Vector2f step(spacing.x + size.x, spacing.y + size.y);

    grid.buttonSize = size;
    grid.centers.reserve(count);
    for (int i = 0; i < total; ++i) {
      grid.centers.emplace_back(start.x + step.x * (i % cols), start.y + step.y * (i / cols)); // orden de lectura
    }

    // La tarjeta envuelve la rejilla con CARD_PADDING de margen por cada lado.
    const sf::Vector2f gridSize(step.x * (cols - 1) + size.x, step.y * (rows - 1) + size.y);
    const sf::Vector2f cardSize = gridSize + sf::Vector2f(CARD_PADDING * 2, CARD_PADDING * 2);
    const sf::Vector2f cardCenter = start - size / 2.f + gridSize / 2.f;
    grid.card = sf::FloatRect(cardCenter - cardSize / 2.f, cardSize);
    return grid;
  }
} // namespace Menu
