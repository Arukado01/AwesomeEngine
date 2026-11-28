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
  // Un nombre desconocido se rechaza aquí: antes llegaba al motor y lo cerraba con un assert.
  if (!registered_.empty() && !registered_.contains(name)) {
    LOG_ERROR("Scene '{}' is not registered; staying in '{}'", name, currentScene_);
    return false;
  }
  if (nextScene_) {
    return false; // ya hay un cambio pendiente en este frame: gana el primero
  }
  nextScene_ = name;
  return true;
}

void SceneManager::RestartCurrentScene() { ChangeScene(currentScene_); }

bool SceneManager::FetchQuit() { return std::exchange(quitRequested_, false); }

void SceneManager::SetRegisteredScenes(const std::vector<std::string> &names) {
  registered_ = std::set<std::string, std::less<>>(names.begin(), names.end());
}
