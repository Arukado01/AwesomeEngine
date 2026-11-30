#pragma once

#include "Core/EngineHost.h"

#include <SFML/Window/Event.hpp>

// Qué eventos del editor llegan al juego alojado.
namespace AeEditor {
  // Destino de un evento.
  enum class GameRoute {
    Editor, // solo Dear ImGui
    Game, // solo el juego, teclado con foco de juego
    Both, // los dos, ratón sobre la vista con foco
    Dropped // nadie, como teclas repetidas o mandos de otra ventana
  };

  // Foco de juego por clic, Mayús+F1 lo devuelve al editor.
  class GameInput {
  private:
    bool focus_ = false;
    KeyRepeatFilter repeats_; // las teclas repetidas no llegan al juego

  public:
    // Destino de un evento, sin foco nada llega al juego.
    GameRoute Route(const sf::Event &event, bool overView, bool mainWindow);
    void SetFocus(bool focus); // también desde la interfaz, como al cerrar la vista
    bool Focused() const { return focus_; }
  };

  bool IsReleaseFocusKey(const sf::Event &event); // Mayús+F1
} // namespace AeEditor
