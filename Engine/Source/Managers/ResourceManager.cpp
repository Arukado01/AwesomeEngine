#include "Managers/ResourceManager.h"
#include "Utils/Log.h"

#include <algorithm>
#include <utility>

/* Cada recurso se carga en una variable local y solo entra en la caché si la carga funciona.
   Un fallo no deja rastro, así que el siguiente intento vuelve a leer el disco.
   unordered_map no cambia de sitio sus elementos al crecer: los punteros entregados siguen valiendo. */
sf::Texture *ResourceManager::FetchTexture(const std::string &filename) {
  if (const auto cached = textures_.find(filename); cached != textures_.end()) {
    return &cached->second;
  }

  sf::Texture texture;
  if (!texture.loadFromFile("Content/Textures/" + filename)) {
    LOG_ERROR("Failed to load texture: {}", filename);
    return nullptr;
  }

  return &textures_.emplace(filename, std::move(texture)).first->second;
}

sf::SoundBuffer *ResourceManager::FetchSound(const std::string &filename) {
  return AcquireSound(filename).get();
}

/* Comparte el buffer cargado para que los sonidos puedan conservarlo durante su reproducción. */
std::shared_ptr<sf::SoundBuffer> ResourceManager::AcquireSound(const std::string &filename) {
  if (!sounds_.contains(filename)) {
    auto buffer = std::make_shared<sf::SoundBuffer>();
    if (!buffer->loadFromFile("Content/Sounds/" + filename)) {
      LOG_ERROR("Failed to load sound: {}", filename);
      return {};
    }
    sounds_.emplace(filename, std::move(buffer));
  }
  return sounds_.at(filename);
}

sf::Font *ResourceManager::FetchFont(const std::string &filename) {
  if (const auto cached = fonts_.find(filename); cached != fonts_.end()) {
    return &cached->second;
  }

  sf::Font font;
  if (!font.openFromFile("Content/Fonts/" + filename)) {
    LOG_ERROR("Failed to load font: {}", filename);
    return nullptr;
  }

  // Mover es seguro: FreeType lee de un flujo en memoria dinámica que viaja con la fuente.
  return &fonts_.emplace(filename, std::move(font)).first->second;
}

std::optional<sf::Music>
ResourceManager::FetchMusic(const std::string &filename) const {
  sf::Music music;

  if (!music.openFromFile("Content/Musics/" + filename)) {
    LOG_ERROR("Failed to load music: {}", filename);
    return std::nullopt;
  }

  return music;
}

// Solo lo que entró en la caché: un fallo no deja rastro aquí, lo deja en el registro.
LoadedResources ResourceManager::Loaded() const {
  const auto names = [](const auto &cache) {
    std::vector<std::string> list;
    list.reserve(cache.size());
    for (const auto &entry : cache) {
      list.push_back(entry.first);
    }
    std::ranges::sort(list);
    return list;
  };
  return {names(textures_), names(sounds_), names(fonts_)};
}
