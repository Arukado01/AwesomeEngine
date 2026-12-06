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
  std::set<std::string, std::less<>> registered_; // escenas registradas
  ScenePolicy policy_; // lo que la escena actual atiende ella misma
  bool quitRequested_ = false; // la escena pidió cerrar el juego

public:
  bool ChangeScene(std::string_view name); // false si no existe o ya hay un cambio
  void RestartCurrentScene();
  void SetRegisteredScenes(const std::vector<std::string> &names); // el motor la llama al crear las escenas

  /* Nombre de la escena activa actual. */
  const std::string &CurrentScene() const { return currentScene_; }

  void SetPolicy(const ScenePolicy &policy) { policy_ = policy; } // la escena gestiona su pausa o el cierre
  const ScenePolicy &GetPolicy() const { return policy_; }
  void ResetPolicy() { policy_ = {}; } // vuelve a la política por defecto

  void RequestQuit() { quitRequested_ = true; } // pide cerrar el juego
  bool QuitRequested() const { return quitRequested_; } // hay un cierre pedido que el motor todavía no atendió

private:
  friend class Engine;

  std::optional<std::string> FetchNextScene();
  bool FetchQuit(); // true una sola vez por cada cierre pedido
};
