#pragma once
#include <SFML/Graphics/View.hpp>
#include <SFML/System/Vector2.hpp>

// Rectángulo de la ventana donde se presenta el juego.
struct PresentationSurface {
  sf::Vector2i position; // esquina superior izquierda en la ventana
  sf::Vector2u size; // ancho y alto en píxeles

  bool operator==(const PresentationSurface &) const = default;
};

// Viewport de una vista encajada en la superficie.
sf::View PlaceInWindow(const sf::View &surfaceView, const PresentationSurface &surface, sf::Vector2u windowSize);
