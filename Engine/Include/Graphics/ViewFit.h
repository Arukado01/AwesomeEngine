#pragma once
#include <SFML/Graphics/View.hpp>

// Encaja el diseño centrado y sin deformar; con integerScale usa el mayor múltiplo entero que quepa. Con extend no deja
// bandas: el diseño empieza en la esquina de la ventana y, con la misma escala, crece por el lado que sobra hasta ocuparla.
sf::View FitDesignView(sf::Vector2f designSize, sf::Vector2u windowSize, bool integerScale, bool extend = false);

// La de la interfaz del motor (TGUI y sus diálogos): con bandas, salvo si la escena extiende su diseño y también su interfaz; entonces, la misma que la escena.
sf::View FitInterfaceView(sf::Vector2f designSize, sf::Vector2u windowSize, bool integerScale, bool extend, bool extendInterface);

// Píxeles de ventana que ocupa una unidad de diseño con esa vista; cero si la ventana no tiene área.
float DesignScale(const sf::View &view, sf::Vector2u windowSize);
