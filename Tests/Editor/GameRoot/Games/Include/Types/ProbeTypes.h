#pragma once

#include "Config/ProbeConfig.h"

#include <cstddef>

namespace Probe {
  // Acciones lógicas de la escena; Start las enlaza a teclado y mando.
  enum Action {
    MoveLeft,
    MoveRight,
    MoveUp,
    MoveDown,
    ChangeColor
  };

  // Marcador controlado por el jugador.
  struct Marker {
    sf::RectangleShape shape; // forma dibujada
    std::size_t color = 0; // índice dentro de MARKER_COLORS
  };
} // namespace Probe
