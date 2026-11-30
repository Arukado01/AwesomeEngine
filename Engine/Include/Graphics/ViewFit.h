#pragma once
#include <SFML/Graphics/View.hpp>

// Encaja el diseño centrado y sin deformar; con integerScale usa el mayor múltiplo entero que quepa. Con extend no deja
// bandas: el diseño empieza en la esquina de la ventana y, con la misma escala, crece por el lado que sobra hasta ocuparla.
sf::View FitDesignView(sf::Vector2f designSize, sf::Vector2u windowSize, bool integerScale, bool extend = false);

// Píxeles de ventana que ocupa una unidad de diseño con esa vista; cero si la ventana no tiene área.
float DesignScale(const sf::View &view, sf::Vector2u windowSize);
