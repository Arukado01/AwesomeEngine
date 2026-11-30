#pragma once
#include <SFML/Graphics/View.hpp>
#include <SFML/System/Vector2.hpp>

// Rectángulo del área cliente de la ventana donde se presenta el juego; puede salirse de ella si se muestra en otra ventana.
struct PresentationSurface {
  sf::Vector2i position; // esquina superior izquierda, en píxeles del área cliente de la ventana
  sf::Vector2u size; // ancho y alto en píxeles

  bool operator==(const PresentationSurface &) const = default;
};

// Expresa como fracción de la ventana el viewport de una vista encajada en la superficie; el mundo de la vista no cambia.
sf::View PlaceInWindow(const sf::View &surfaceView, const PresentationSurface &surface, sf::Vector2u windowSize);
