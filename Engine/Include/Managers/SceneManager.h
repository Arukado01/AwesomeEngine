#pragma once

#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

class SceneManager {
private:
  std::string currentScene_;
  std::optional<std::string> nextScene_;
  std::set<std::string, std::less<>> registered_; // escenas que existen; vacío: se acepta cualquier nombre

public:
  bool ChangeScene(std::string_view name); // false si la escena no existe o ya hay un cambio pendiente
  void RestartCurrentScene();
  void SetRegisteredScenes(const std::vector<std::string> &names); // el motor la llama al crear las escenas

  /* Nombre de la escena activa actual. */
  const std::string &CurrentScene() const { return currentScene_; }

private:
  friend class Engine;

  std::optional<std::string> FetchNextScene();
};
