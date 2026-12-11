#pragma once
#include <SFML/Graphics/View.hpp>

// Encaja el diseño centrado y sin deformar, o lo extiende sin bandas.
sf::View FitDesignView(sf::Vector2f designSize, sf::Vector2u windowSize, bool integerScale, bool extend = false);

// Vista de la interfaz, con bandas o extendida como la escena.
sf::View FitInterfaceView(sf::Vector2f designSize, sf::Vector2u windowSize, bool integerScale, bool extend, bool extendInterface);

// Píxeles de ventana por unidad de diseño.
float DesignScale(const sf::View &view, sf::Vector2u windowSize);
