#pragma once

#include "IslaCapabilities.h"
#include "Scene/Document/DocumentScene.h"

#include <string>

// Constantes de Isla que el nivel no fija.
namespace Isla {
  // --- Nivel ---
  const std::string FIRST_LEVEL = "Main"; // Content/Scenes/Isla/<nivel>.json que se abre al entrar

  // --- Comportamiento PlayerController ---
  const double PLAYER_SPEED = 260; // píxeles por segundo, el nivel puede cambiarla
  const double PLAYER_MAX_SPEED = 2000; // la mayor que acepta el parámetro "speed"
  const float STICK_THRESHOLD = 0.25f; // inclinación mínima del stick para moverse
  const sf::Color GOAL_COLOR(255, 215, 90); // tinte del jugador mientras está en la meta

  // --- Ayuda en pantalla ---
  const std::string HINT_TEXT = ""; // sin texto, se compara con la vista de edición
  const unsigned HINT_TEXT_SIZE = 18; // tamaño de letra de la ayuda
  const sf::Color HINT_COLOR(200, 200, 230); // color de la ayuda
  const float HINT_MARGIN = 30.f; // distancia de la ayuda al borde inferior
} // namespace Isla
