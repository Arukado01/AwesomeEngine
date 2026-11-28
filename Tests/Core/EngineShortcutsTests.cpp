#include "Core/EngineShortcuts.h"
#include "TestSupport.h"

#include <initializer_list>

namespace {
  using Scan = sf::Keyboard::Scan;

  // Pulsación de una tecla tal como la entrega SFML.
  sf::Event::KeyPressed Key(Scan scancode, bool alt = false) {
    return {.code = sf::Keyboard::Key::Unknown, .scancode = scancode, .alt = alt};
  }
} // namespace

int main() {
  const ScenePolicy engineOwned; // valores por defecto: todo lo atiende el motor
  const ScenePolicy ownPause{.handlesPause = true};
  const ScenePolicy ownClose{.handlesClose = true};

  // 1. Por defecto nada cambia: los atajos de siempre, con y sin cambio de pantalla pendiente.
  {
    EXPECT_TRUE(engineOwned == ScenePolicy{} && !engineOwned.handlesPause && !engineOwned.handlesClose);
    EXPECT_TRUE(KeyShortcut(Key(Scan::F12), engineOwned, false) == EngineShortcut::Screenshot);
    EXPECT_TRUE(KeyShortcut(Key(Scan::R), engineOwned, false) == EngineShortcut::Restart);
    EXPECT_TRUE(KeyShortcut(Key(Scan::M), engineOwned, false) == EngineShortcut::Menu);
    EXPECT_TRUE(KeyShortcut(Key(Scan::Escape), engineOwned, false) == EngineShortcut::Pause);
    EXPECT_TRUE(KeyShortcut(Key(Scan::Escape), engineOwned, true) == EngineShortcut::Pause); // revierte el cambio de pantalla
    EXPECT_TRUE(KeyShortcut(Key(Scan::Enter, true), engineOwned, false) == EngineShortcut::Fullscreen);
    EXPECT_TRUE(KeyShortcut(Key(Scan::NumpadEnter, true), engineOwned, false) == EngineShortcut::Fullscreen);
    EXPECT_TRUE(KeyShortcut(Key(Scan::Enter), engineOwned, true) == EngineShortcut::DisplayConfirm);
    EXPECT_TRUE(KeyShortcut(Key(Scan::NumpadEnter), engineOwned, true) == EngineShortcut::DisplayConfirm);
    EXPECT_TRUE(KeyShortcut(Key(Scan::Enter), engineOwned, false) == EngineShortcut::None); // sin nada pendiente es una tecla más
    for (const Scan other : {Scan::A, Scan::Space, Scan::F11, Scan::Tab, Scan::Up}) {
      EXPECT_TRUE(KeyShortcut(Key(other), engineOwned, false) == EngineShortcut::None);
    }
    EXPECT_TRUE(PadShortcut(GamepadButton::Start, engineOwned, false) == EngineShortcut::Pause);
    EXPECT_TRUE(PadShortcut(GamepadButton::Select, engineOwned, false) == EngineShortcut::Menu);
    EXPECT_TRUE(PadShortcut(GamepadButton::South, engineOwned, false) == EngineShortcut::None);
  }

  // 2. Una escena que atiende su pausa recibe Esc, R, M, Start y Select: el motor no hace nada con ellos.
  {
    for (const Scan key : {Scan::Escape, Scan::R, Scan::M}) {
      EXPECT_TRUE(KeyShortcut(Key(key), ownPause, false) == EngineShortcut::None);
    }
    for (const GamepadButton button : {GamepadButton::Start, GamepadButton::Select}) {
      EXPECT_TRUE(PadShortcut(button, ownPause, false) == EngineShortcut::None);
    }
    // La captura y la pantalla completa siguen siendo del motor.
    EXPECT_TRUE(KeyShortcut(Key(Scan::F12), ownPause, false) == EngineShortcut::Screenshot);
    EXPECT_TRUE(KeyShortcut(Key(Scan::Enter, true), ownPause, false) == EngineShortcut::Fullscreen);
  }

  // 3. Con un cambio de pantalla sin confirmar, la pregunta del motor manda también en esa escena: Esc y Start la
  //    revierten y Enter la mantiene; R y M siguen siendo de la escena.
  {
    EXPECT_TRUE(KeyShortcut(Key(Scan::Escape), ownPause, true) == EngineShortcut::Pause);
    EXPECT_TRUE(PadShortcut(GamepadButton::Start, ownPause, true) == EngineShortcut::Pause);
    EXPECT_TRUE(KeyShortcut(Key(Scan::Enter), ownPause, true) == EngineShortcut::DisplayConfirm);
    EXPECT_TRUE(KeyShortcut(Key(Scan::R), ownPause, true) == EngineShortcut::None);
    EXPECT_TRUE(KeyShortcut(Key(Scan::M), ownPause, true) == EngineShortcut::None);
    EXPECT_TRUE(PadShortcut(GamepadButton::Select, ownPause, true) == EngineShortcut::None);
  }

  // 4. Atender el cierre no cambia los atajos, y atender la pausa no cambia el cierre.
  {
    EXPECT_TRUE(KeyShortcut(Key(Scan::Escape), ownClose, false) == EngineShortcut::Pause);
    EXPECT_TRUE(KeyShortcut(Key(Scan::M), ownClose, false) == EngineShortcut::Menu);
    EXPECT_FALSE(SceneHandlesClose(ownPause, false));
  }

  // 5. El cierre de la ventana: por defecto cierra el motor; la escena que lo pide decide ella, salvo con una ventana
  //    modal abierta, porque entonces no le llegan eventos.
  {
    EXPECT_FALSE(SceneHandlesClose(engineOwned, false));
    EXPECT_FALSE(SceneHandlesClose(engineOwned, true));
    EXPECT_TRUE(SceneHandlesClose(ownClose, false));
    EXPECT_FALSE(SceneHandlesClose(ownClose, true));
  }

  return TestSupport::Result();
}
