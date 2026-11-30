#pragma once

#include "ProbeCapabilities.h"
#include "Scene/Scene.h"

#include <array>
#include <string>

// Constantes de Probe: colores, tamaños y velocidades se ajustan aquí sin tocar la lógica de la escena.
// Las capacidades activas se consultan en Probe::Capabilities y se cambian en Games/Projects/Probe.json.
namespace Probe {
  // --- Tablero: la muestra estática de la plantilla ---
  const float BOARD_MARGIN = 60.f; // distancia del tablero a los bordes de la ventana, en píxeles
  const float BOARD_OUTLINE_THICKNESS = 3.f; // grosor del borde del tablero
  const sf::Color BOARD_COLOR(30, 34, 52); // fondo del tablero
  const sf::Color BOARD_BORDER_COLOR(150, 150, 225); // borde lavanda, como el menú del motor

  // --- Marcador que mueve el jugador ---
  const sf::Vector2f MARKER_SIZE(64.f, 64.f); // ancho y alto, en píxeles
  const float MARKER_SPEED = 320.f; // velocidad, en píxeles por segundo
  const float STICK_THRESHOLD = 0.25f; // inclinación mínima del stick para moverse
  const std::array<sf::Color, 3> MARKER_COLORS = {sf::Color(120, 200, 255), sf::Color(255, 190, 90),
                                                  sf::Color(150, 230, 140)}; // se alternan con la acción de color

  // --- Ayuda en pantalla ---
  const std::string HINT_TEXT = "Move: Arrows / WASD   Color: Space   Pause: Esc"; // recordatorio de controles
  const unsigned HINT_TEXT_SIZE = 18; // tamaño de letra de la ayuda
  const sf::Color HINT_COLOR(200, 200, 230); // color de la ayuda
} // namespace Probe
