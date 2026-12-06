#pragma once
#include <SFML/Graphics/View.hpp>

// Encaja el diseño centrado y sin deformar, o lo extiende sin bandas.
sf::View FitDesignView(sf::Vector2f designSize, sf::Vector2u windowSize, bool integerScale, bool extend = false);

// Píxeles de ventana por unidad de diseño.
float DesignScale(const sf::View &view, sf::Vector2u windowSize);
