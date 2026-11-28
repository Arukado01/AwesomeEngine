#include "Core/EngineShortcuts.h"

EngineShortcut KeyShortcut(const sf::Event::KeyPressed &key, const ScenePolicy &policy, bool displayPending) {
  using Scan = sf::Keyboard::Scan;
  const bool enter = key.scancode == Scan::Enter || key.scancode == Scan::NumpadEnter;
  if (key.scancode == Scan::F12) {
    return EngineShortcut::Screenshot;
  }
  if (key.alt && enter) {
    return EngineShortcut::Fullscreen;
  }
  if (enter) {
    return displayPending ? EngineShortcut::DisplayConfirm : EngineShortcut::None;
  }
  if (key.scancode == Scan::Escape && displayPending) {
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
  if (button == GamepadButton::Start && displayPending) {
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
