#pragma once
#include <SFML/Graphics/View.hpp>

// Encaja el diseño centrado y sin deformar; con integerScale usa el mayor múltiplo entero que quepa.
sf::View FitDesignView(sf::Vector2f designSize, sf::Vector2u windowSize, bool integerScale);
