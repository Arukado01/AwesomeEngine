#include "Graphics/PresentationSurface.h"

#include <SFML/Graphics/Rect.hpp>

sf::View PlaceInWindow(const sf::View &surfaceView, const PresentationSurface &surface, sf::Vector2u windowSize) {
  sf::View view = surfaceView;
  const sf::Vector2f window(windowSize);
  if (window.x <= 0.f || window.y <= 0.f) {
    return view; // ventana minimizada
  }

  // Pasa el viewport de la superficie a la ventana.
  const sf::Vector2f size(surface.size);
  const sf::FloatRect inner = surfaceView.getViewport();
  view.setViewport(sf::FloatRect((sf::Vector2f(surface.position) + inner.position.componentWiseMul(size)).componentWiseDiv(window),
                                 inner.size.componentWiseMul(size).componentWiseDiv(window)));
  return view;
}
