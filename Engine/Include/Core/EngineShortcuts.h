#pragma once
#include <SFML/Window/Event.hpp>

#include "Scene/ScenePolicy.h"
#include "Utils/InputBindings.h"

// Atajos del motor antes de que la escena reciba la entrada.
enum class EngineShortcut {
  None, // ningún atajo
  Screenshot, // F12 hace una captura
  Restart, // R reinicia la escena
  Menu, // M o Select vuelve al menú
  Pause, // Esc o Start abre la pausa o revierte el cambio
  Fullscreen, // Alt+Enter alterna la pantalla completa
  DisplayConfirm // Enter mantiene el cambio de pantalla
};

// El motor enseña la pregunta del cambio de pantalla.
bool EngineAsksDisplay(const ScenePolicy &policy, bool displayPending);

// Atajo de una tecla.
EngineShortcut KeyShortcut(const sf::Event::KeyPressed &key, const ScenePolicy &policy, bool displayPending);

// Atajo de un botón del mando.
EngineShortcut PadShortcut(GamepadButton button, const ScenePolicy &policy, bool displayPending);

// La escena recibe el cierre de la ventana.
bool SceneHandlesClose(const ScenePolicy &policy, bool modalOpen);
