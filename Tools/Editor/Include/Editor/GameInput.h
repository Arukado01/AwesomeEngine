#pragma once

#include "Core/EngineHost.h"

#include <SFML/Window/Event.hpp>

// Qué eventos de las ventanas del editor llegan al juego alojado (Docs 12 §5 y §10, 4C.7). Sin interfaz: se prueba sin ventana.
namespace AeEditor {
  // Destino de un evento.
  enum class GameRoute {
    Editor, // solo Dear ImGui
    Game, // solo el juego: el teclado con foco de juego
    Both, // los dos: el ratón sobre la vista con foco de juego
    Dropped // nadie: una repetición de tecla o el mando de una ventana que no es la principal
  };

  // Foco de juego y destino de cada evento: un clic en la vista da el foco; un clic fuera o Mayús+F1 lo devuelve al editor.
  class GameInput {
  private:
    bool focus_ = false;
    KeyRepeatFilter repeats_; // la ventana del editor repite teclas para sus campos de texto; al juego no le llegan

  public:
    // overView: el puntero está sobre la imagen de la vista; mainWindow: el evento salió de la principal. Sin foco, nada al juego.
    GameRoute Route(const sf::Event &event, bool overView, bool mainWindow);
    void SetFocus(bool focus); // también desde la interfaz: cerrar la vista o pedirlo con un botón
    bool Focused() const { return focus_; }
  };

  bool IsReleaseFocusKey(const sf::Event &event); // Mayús+F1
} // namespace AeEditor
