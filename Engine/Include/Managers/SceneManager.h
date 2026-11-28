#pragma once

#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "Scene/ScenePolicy.h"

class SceneManager {
private:
  std::string currentScene_;
  std::optional<std::string> nextScene_;
  std::set<std::string, std::less<>> registered_; // escenas que existen; vacío: se acepta cualquier nombre
  ScenePolicy policy_; // lo que la escena actual atiende ella misma
  bool quitRequested_ = false; // la escena pidió cerrar el juego y el motor aún no lo ha hecho

public:
  bool ChangeScene(std::string_view name); // false si la escena no existe o ya hay un cambio pendiente
  void RestartCurrentScene();
  void SetRegisteredScenes(const std::vector<std::string> &names); // el motor la llama al crear las escenas

  /* Nombre de la escena activa actual. */
  const std::string &CurrentScene() const { return currentScene_; }

  void SetPolicy(const ScenePolicy &policy) { policy_ = policy; } // la escena se queda con su pausa o con el cierre de la ventana
  const ScenePolicy &GetPolicy() const { return policy_; }
  void ResetPolicy() { policy_ = {}; } // vuelve a los valores por defecto: todo lo atiende el motor

  void RequestQuit() { quitRequested_ = true; } // cierra el juego al acabar los eventos del frame; con anfitrión, decide él
  bool QuitRequested() const { return quitRequested_; } // hay un cierre pedido que el motor todavía no atendió

private:
  friend class Engine;

  std::optional<std::string> FetchNextScene();
  bool FetchQuit(); // true una sola vez por cada cierre pedido
};
