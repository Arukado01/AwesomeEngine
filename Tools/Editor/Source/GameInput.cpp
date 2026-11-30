#include "Editor/GameInput.h"

namespace AeEditor {
  namespace {
    // Cerrar, tamaño y foco de la ventana son del editor.
    bool IsWindowEvent(const sf::Event &event) {
      return event.is<sf::Event::Closed>() || event.is<sf::Event::Resized>() || event.is<sf::Event::FocusLost>() ||
             event.is<sf::Event::FocusGained>() || event.is<sf::Event::MouseEntered>() || event.is<sf::Event::MouseLeft>();
    }

    bool IsKeyboard(const sf::Event &event) {
      return event.is<sf::Event::KeyPressed>() || event.is<sf::Event::KeyReleased>() || event.is<sf::Event::TextEntered>();
    }

    bool IsJoystick(const sf::Event &event) {
      return event.is<sf::Event::JoystickButtonPressed>() || event.is<sf::Event::JoystickButtonReleased>() ||
             event.is<sf::Event::JoystickMoved>() || event.is<sf::Event::JoystickConnected>() || event.is<sf::Event::JoystickDisconnected>();
    }

    // Ratón y tacto van a donde esté el puntero.
    bool IsPointer(const sf::Event &event) {
      return event.is<sf::Event::MouseMoved>() || event.is<sf::Event::MouseButtonPressed>() || event.is<sf::Event::MouseWheelScrolled>() ||
             event.is<sf::Event::TouchBegan>() || event.is<sf::Event::TouchMoved>() || event.is<sf::Event::TouchEnded>();
    }
  } // namespace

  bool IsReleaseFocusKey(const sf::Event &event) {
    const auto *key = event.getIf<sf::Event::KeyPressed>();
    return key != nullptr && key->scancode == sf::Keyboard::Scan::F1 && key->shift;
  }

  void GameInput::SetFocus(bool focus) {
    if (focus_ && !focus) {
      repeats_.Reset(); // las sueltas pendientes ya no llegarán al juego
    }
    focus_ = focus;
  }

  GameRoute GameInput::Route(const sf::Event &event, bool overView, bool mainWindow) {
    if (IsWindowEvent(event)) {
      return GameRoute::Editor;
    }
    if (event.is<sf::Event::MouseButtonPressed>()) {
      SetFocus(overView); // clic en la vista da el foco, fuera lo quita
      return overView ? GameRoute::Both : GameRoute::Editor;
    }
    if (!focus_) {
      return IsJoystick(event) ? GameRoute::Dropped : GameRoute::Editor;
    }
    if (IsReleaseFocusKey(event)) {
      SetFocus(false);
      return GameRoute::Editor;
    }
    if (IsKeyboard(event)) {
      return repeats_.Accept(event) ? GameRoute::Game : GameRoute::Dropped;
    }
    if (IsJoystick(event)) {
      return mainWindow ? GameRoute::Game : GameRoute::Dropped; // cada ventana sondea el mando, solo vale una
    }
    if (event.is<sf::Event::MouseButtonReleased>()) {
      return GameRoute::Both; // la suelta llega aunque el puntero ya esté fuera
    }
    if (event.is<sf::Event::MouseMovedRaw>()) {
      return GameRoute::Game; // movimiento relativo para cámaras, ImGui no lo usa
    }
    if (IsPointer(event)) {
      return overView ? GameRoute::Both : GameRoute::Editor;
    }
    return GameRoute::Game; // sensores y demás, solo para el juego
  }
} // namespace AeEditor
