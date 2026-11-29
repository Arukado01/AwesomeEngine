#pragma once

#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>

#include <cstddef>
#include <vector>

// Geometría del menú principal separada de la escena: se calcula y se prueba sin ventana.
namespace Menu {
  constexpr int BUTTONS_PER_ROW = 2; // columnas como máximo
  constexpr float BUTTONS_PADDING_RATIO = 0.5f; // hueco entre botones, en fracción de un botón
  constexpr float CARD_PADDING = 24.f; // margen de la tarjeta alrededor de la rejilla, en píxeles
  constexpr float MENU_HEADER_HEIGHT_RATIO = 0.14f; // alto del encabezado (logo y título)
  constexpr float MENU_FOOTER_HEIGHT_RATIO = 0.06f; // alto del pie (ayuda de navegación)

  // Rejilla de botones del menú principal.
  struct ButtonGrid {
    sf::Vector2f buttonSize; // ancho y alto comunes a todos los botones
    std::vector<sf::Vector2f> centers; // centro de cada botón, en el orden del menú
    sf::FloatRect card; // tarjeta que rodea la rejilla, margen incluido
  };

  // Reparte count botones en la zona media de la ventana; sin juegos devuelve una rejilla vacía sin dividir entre cero.
  ButtonGrid LayoutButtons(std::size_t count, sf::Vector2f windowSize);
} // namespace Menu
