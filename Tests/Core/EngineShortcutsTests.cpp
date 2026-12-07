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
  const ScenePolicy engineOwned; // por defecto todo lo atiende el motor
  const ScenePolicy ownPause{.handlesPause = true};
  const ScenePolicy ownClose{.handlesClose = true};

  // Por defecto los atajos no cambian.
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

  // La escena con pausa propia recibe sus teclas.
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

  // La pregunta de pantalla del motor manda sobre la escena.
  {
    EXPECT_TRUE(KeyShortcut(Key(Scan::Escape), ownPause, true) == EngineShortcut::Pause);
    EXPECT_TRUE(PadShortcut(GamepadButton::Start, ownPause, true) == EngineShortcut::Pause);
    EXPECT_TRUE(KeyShortcut(Key(Scan::Enter), ownPause, true) == EngineShortcut::DisplayConfirm);
    EXPECT_TRUE(KeyShortcut(Key(Scan::R), ownPause, true) == EngineShortcut::None);
    EXPECT_TRUE(KeyShortcut(Key(Scan::M), ownPause, true) == EngineShortcut::None);
    EXPECT_TRUE(PadShortcut(GamepadButton::Select, ownPause, true) == EngineShortcut::None);
  }

  // Pausa y cierre se atienden por separado.
  {
    EXPECT_TRUE(KeyShortcut(Key(Scan::Escape), ownClose, false) == EngineShortcut::Pause);
    EXPECT_TRUE(KeyShortcut(Key(Scan::M), ownClose, false) == EngineShortcut::Menu);
    EXPECT_FALSE(SceneHandlesClose(ownPause, false));
  }

  // La escena decide el cierre salvo con ventana modal.
  {
    EXPECT_FALSE(SceneHandlesClose(engineOwned, false));
    EXPECT_FALSE(SceneHandlesClose(engineOwned, true));
    EXPECT_TRUE(SceneHandlesClose(ownClose, false));
    EXPECT_FALSE(SceneHandlesClose(ownClose, true));
  }

  // La escena puede hacer su propia pregunta de pantalla.
  {
    const ScenePolicy ownPrompt{.handlesPause = true, .handlesDisplayPrompt = true};
    EXPECT_TRUE(!engineOwned.handlesDisplayPrompt && !ownPause.handlesDisplayPrompt && !ownClose.handlesDisplayPrompt);
    EXPECT_TRUE(EngineAsksDisplay(engineOwned, true) && EngineAsksDisplay(ownPause, true) && EngineAsksDisplay(ownClose, true));
    EXPECT_FALSE(EngineAsksDisplay(engineOwned, false)); // sin cambio pendiente no pregunta nadie
    EXPECT_FALSE(EngineAsksDisplay(ownPrompt, true));
    EXPECT_FALSE(EngineAsksDisplay(ownPrompt, false));
    EXPECT_TRUE(KeyShortcut(Key(Scan::Enter), ownPrompt, true) == EngineShortcut::None);
    EXPECT_TRUE(KeyShortcut(Key(Scan::NumpadEnter), ownPrompt, true) == EngineShortcut::None);
    EXPECT_TRUE(KeyShortcut(Key(Scan::Escape), ownPrompt, true) == EngineShortcut::None);
    EXPECT_TRUE(PadShortcut(GamepadButton::Start, ownPrompt, true) == EngineShortcut::None);
    EXPECT_TRUE(KeyShortcut(Key(Scan::Enter, true), ownPrompt, true) == EngineShortcut::Fullscreen);
    EXPECT_TRUE(KeyShortcut(Key(Scan::F12), ownPrompt, true) == EngineShortcut::Screenshot);
    // Sin pausa propia, Esc revierte y Enter es suyo.
    const ScenePolicy onlyPrompt{.handlesDisplayPrompt = true};
    EXPECT_TRUE(KeyShortcut(Key(Scan::Escape), onlyPrompt, true) == EngineShortcut::Pause);
    EXPECT_TRUE(PadShortcut(GamepadButton::Start, onlyPrompt, true) == EngineShortcut::Pause);
    EXPECT_TRUE(KeyShortcut(Key(Scan::Enter), onlyPrompt, true) == EngineShortcut::None);
  }

  return TestSupport::Result();
}
