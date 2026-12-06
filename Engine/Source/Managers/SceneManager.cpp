#include "Managers/SceneManager.h"

#include <utility>

#include "Utils/Log.h"

std::optional<std::string> SceneManager::FetchNextScene() {
  if (nextScene_) {
    if (currentScene_ == *nextScene_) {
      LOG_INFO("Restarting Scene: {}", currentScene_);
    } else {
      LOG_INFO("Changing Scene to: {}", *nextScene_);
    }

    currentScene_ = *nextScene_;
    return std::exchange(nextScene_, std::nullopt);
  }

  return std::nullopt;
}

bool SceneManager::ChangeScene(std::string_view name) {
  // Rechaza los nombres de escena desconocidos.
  if (!registered_.empty() && !registered_.contains(name)) {
    LOG_ERROR("Scene '{}' is not registered; staying in '{}'", name, currentScene_);
    return false;
  }
  if (nextScene_) {
    return false; // gana el primer cambio del frame
  }
  nextScene_ = name;
  return true;
}

void SceneManager::RestartCurrentScene() { ChangeScene(currentScene_); }

bool SceneManager::FetchQuit() { return std::exchange(quitRequested_, false); }

void SceneManager::SetRegisteredScenes(const std::vector<std::string> &names) {
  registered_ = std::set<std::string, std::less<>>(names.begin(), names.end());
}
