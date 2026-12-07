#include "Core/EngineShortcuts.h"

bool EngineAsksDisplay(const ScenePolicy &policy, bool displayPending) { return displayPending && !policy.handlesDisplayPrompt; }

EngineShortcut KeyShortcut(const sf::Event::KeyPressed &key, const ScenePolicy &policy, bool displayPending) {
  using Scan = sf::Keyboard::Scan;
  const bool enter = key.scancode == Scan::Enter || key.scancode == Scan::NumpadEnter;
  const bool asking = EngineAsksDisplay(policy, displayPending); // si pregunta la escena, Enter y Esc le llegan a ella
  if (key.scancode == Scan::F12) {
    return EngineShortcut::Screenshot;
  }
  if (key.alt && enter) {
    return EngineShortcut::Fullscreen;
  }
  if (enter) {
    return asking ? EngineShortcut::DisplayConfirm : EngineShortcut::None;
  }
  if (key.scancode == Scan::Escape && asking) {
    return EngineShortcut::Pause; // con la pregunta de pantalla abierta, Esc la responde aunque la escena lleve su pausa
  }
  if (policy.handlesPause) {
    return EngineShortcut::None; // Esc, R y M son de la escena
  }
  if (key.scancode == Scan::R) {
    return EngineShortcut::Restart;
  }
  if (key.scancode == Scan::M) {
    return EngineShortcut::Menu;
  }
  if (key.scancode == Scan::Escape) {
    return EngineShortcut::Pause;
  }
  return EngineShortcut::None;
}

EngineShortcut PadShortcut(GamepadButton button, const ScenePolicy &policy, bool displayPending) {
  if (button == GamepadButton::Start && EngineAsksDisplay(policy, displayPending)) {
    return EngineShortcut::Pause;
  }
  if (policy.handlesPause) {
    return EngineShortcut::None; // Start y Select son de la escena
  }
  if (button == GamepadButton::Select) {
    return EngineShortcut::Menu;
  }
  if (button == GamepadButton::Start) {
    return EngineShortcut::Pause;
  }
  return EngineShortcut::None;
}

bool SceneHandlesClose(const ScenePolicy &policy, bool modalOpen) { return policy.handlesClose && !modalOpen; }
