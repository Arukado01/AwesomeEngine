#include "Core/EngineVisitor.h"
#include "Core/Engine.h"
#include "Core/EngineShortcuts.h"
#include "Utils/InputBindings.h"

void EngineVisitor::operator()(const sf::Event::Closed &) {
  engine.EventWindowClose();
}

void EngineVisitor::operator()(const sf::Event::Resized &resized) {
  engine.EventWindowResized(resized.size);
}

void EngineVisitor::operator()(const sf::Event::FocusLost &) {
  engine.EventWindowFocusLost();
}

void EngineVisitor::operator()(const sf::Event::FocusGained &) {
  engine.EventWindowFocusGained();
}

void EngineVisitor::operator()(const sf::Event::JoystickConnected &joystick) {
  engine.EventGamepadConnected(joystick.joystickId);
}

void EngineVisitor::operator()(
    const sf::Event::JoystickDisconnected &joystick) {
  engine.EventGamepadDisconnected(joystick.joystickId);
}

// Qué atajo es lo decide EngineShortcuts, según lo que la escena atienda ella misma; aquí solo se ejecuta.
void EngineVisitor::Run(EngineShortcut shortcut) {
  switch (shortcut) {
  case EngineShortcut::Screenshot:
    engine.EventWindowScreenshot();
    break;
  case EngineShortcut::Restart:
    engine.EventSceneRestart();
    break;
  case EngineShortcut::Menu:
    engine.EventSceneMenuReturn();
    break;
  case EngineShortcut::Pause:
    engine.EventOverlayPauseToggle();
    break;
  case EngineShortcut::Fullscreen:
    engine.EventFullscreenToggle(); // Alt + Enter: alternar pantalla completa
    break;
  case EngineShortcut::DisplayConfirm:
    engine.EventDisplayConfirm(); // Enter mantiene el cambio de pantalla pendiente
    break;
  case EngineShortcut::None:
    break;
  }
}

void EngineVisitor::operator()(const sf::Event::KeyPressed &key) {
  Run(KeyShortcut(key, engine.context_.scenes.GetPolicy(), engine.displayConfirmation_.IsPending()));
}

void EngineVisitor::operator()(
    const sf::Event::JoystickButtonPressed &joystick) {
  if (const auto button =
          Input::HardwareToLogical(joystick.button, joystick.joystickId)) {
    Run(PadShortcut(*button, engine.context_.scenes.GetPolicy(), engine.displayConfirmation_.IsPending()));
  }
}
