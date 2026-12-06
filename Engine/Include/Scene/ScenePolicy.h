#pragma once

// Lo que una escena atiende ella misma en lugar del motor; el motor vuelve a estos valores por defecto en cada cambio de escena.
struct ScenePolicy {
  bool handlesPause = false; // Esc, Start, R, M y Select le llegan como cualquier tecla: el motor no abre su pausa, no reinicia la escena ni vuelve al menú
  bool handlesClose = false; // cerrar la ventana le llega como evento Closed y ella decide; para salir llama a SceneManager::RequestQuit

  bool operator==(const ScenePolicy &) const = default;
};
