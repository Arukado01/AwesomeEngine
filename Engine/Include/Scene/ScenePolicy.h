#pragma once

// Lo que una escena atiende en lugar del motor.
struct ScenePolicy {
  bool handlesPause = false; // la escena recibe Esc, Start, R, M y Select
  bool handlesClose = false; // la escena decide qué hacer al cerrar la ventana
  bool handlesDisplayPrompt = false; // la escena pregunta por el cambio de pantalla

  bool operator==(const ScenePolicy &) const = default;
};
