#pragma once
#include <SFML/Window/Event.hpp>

#include "Scene/ScenePolicy.h"
#include "Utils/InputBindings.h"

// Lo que hace el motor con una tecla o un botón del mando antes de que lleguen a la escena.
enum class EngineShortcut {
  None, // nada: es una tecla más para la escena
  Screenshot, // F12: captura de pantalla
  Restart, // R: reinicia la escena
  Menu, // M o Select: vuelve al menú
  Pause, // Esc o Start: abre o cierra la pausa del motor, o revierte un cambio de pantalla sin confirmar
  Fullscreen, // Alt + Enter: alterna la pantalla completa
  DisplayConfirm // Enter: mantiene un cambio de pantalla sin confirmar
};

// true: la pregunta de un cambio de pantalla sin confirmar la enseña el motor. false: no hay ninguno o la hace la escena.
bool EngineAsksDisplay(const ScenePolicy &policy, bool displayPending);

// Atajo de una tecla. displayPending: hay un cambio de pantalla sin confirmar; Esc lo revierte y Enter lo mantiene también
// en una escena que atiende su propia pausa. Si la pregunta la hace la escena, Enter y Esc son suyas.
EngineShortcut KeyShortcut(const sf::Event::KeyPressed &key, const ScenePolicy &policy, bool displayPending);

// Atajo de un botón lógico del mando, con la misma regla.
EngineShortcut PadShortcut(GamepadButton button, const ScenePolicy &policy, bool displayPending);

// true: el cierre de la ventana se deja a la escena, que lo recibe como evento Closed. Con una ventana modal abierta a la
// escena no le llegan eventos y cierra el motor, como siempre.
bool SceneHandlesClose(const ScenePolicy &policy, bool modalOpen);
