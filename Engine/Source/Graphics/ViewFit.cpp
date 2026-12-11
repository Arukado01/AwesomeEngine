#include "Graphics/ViewFit.h"

#include <algorithm>
#include <cmath>

float DesignScale(const sf::View &view, sf::Vector2u windowSize) {
  const float width = view.getSize().x;
  return width > 0.f ? view.getViewport().size.x * static_cast<float>(windowSize.x) / width : 0.f;
}

// extendInterface solo vale con extend: sin diseño extendido la interfaz va siempre en la banda, como la escena.
sf::View FitInterfaceView(sf::Vector2f designSize, sf::Vector2u windowSize, bool integerScale, bool extend, bool extendInterface) {
  return FitDesignView(designSize, windowSize, integerScale, extend && extendInterface);
}

sf::View FitDesignView(sf::Vector2f designSize, sf::Vector2u windowSize, bool integerScale, bool extend) {
  // El mundo de la vista es siempre el rectángulo de diseño; solo cambia dónde se dibuja (el viewport).
  sf::View view(sf::FloatRect({0.f, 0.f}, designSize));

  const sf::Vector2f size(windowSize);
  if (size.x <= 0.f || size.y <= 0.f || designSize.x <= 0.f || designSize.y <= 0.f) {
    return view; // ventana minimizada: sin área útil, viewport por defecto
  }

  const float scale = std::min(size.x / designSize.x, size.y / designSize.y);
  if (extend) {
    // Toda la ventana es contenido: el lado que encaja mide lo que el diseño y el otro, lo que dé la ventana a esa escala.
    const float factor = integerScale && scale >= 1.f ? std::floor(scale) : scale;
    return sf::View(sf::FloatRect({0.f, 0.f}, size / factor));
  }
  if (integerScale && scale >= 1.f) {
    // Cada píxel de diseño ocupa k×k píxeles exactos y el contenido empieza en un píxel entero: pixel art nítido.
    const float factor = std::floor(scale);
    const sf::Vector2f content = designSize * factor;
    const sf::Vector2f offset(std::floor((size.x - content.x) / 2.f), std::floor((size.y - content.y) / 2.f));
    view.setViewport(sf::FloatRect(offset.componentWiseDiv(size), content.componentWiseDiv(size)));
    return view;
  }

  // Encaje fraccionario de siempre: escala uniforme y bandas centradas en el eje que sobra.
  const float windowAspect = size.x / size.y;
  const float designAspect = designSize.x / designSize.y;

  sf::FloatRect viewport({0.f, 0.f}, {1.f, 1.f});
  if (windowAspect > designAspect) { // Ventana más ancha que el diseño: barras a los lados
    viewport.size = {designAspect / windowAspect, 1.f};
    viewport.position = {(1.f - viewport.size.x) / 2.f, 0.f};
  } else { // Ventana más alta que el diseño: barras arriba y abajo
    viewport.size = {1.f, windowAspect / designAspect};
    viewport.position = {0.f, (1.f - viewport.size.y) / 2.f};
  }

  view.setViewport(viewport);
  return view;
}
