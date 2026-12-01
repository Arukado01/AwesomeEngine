#pragma once
#include <SFML/Audio/Music.hpp>
#include <SFML/Audio/SoundBuffer.hpp>
#include <SFML/Graphics/Font.hpp>
#include <SFML/Graphics/Texture.hpp>

#include <optional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// Lo que está en la caché, para las herramientas (Docs 12 §7); las músicas no se guardan: se abren cada vez.
struct LoadedResources {
  std::vector<std::string> textures; // nombres relativos a Content/Textures/, ordenados
  std::vector<std::string> sounds; // relativos a Content/Sounds/
  std::vector<std::string> fonts; // relativos a Content/Fonts/
};

class ResourceManager {
private:
  std::unordered_map<std::string, sf::Texture> textures_;
  std::unordered_map<std::string, std::shared_ptr<sf::SoundBuffer>> sounds_;
  std::unordered_map<std::string, sf::Font> fonts_;

public:
  sf::Texture *FetchTexture(const std::string &filename);
  sf::SoundBuffer *FetchSound(const std::string &filename);
  std::shared_ptr<sf::SoundBuffer> AcquireSound(const std::string &filename);
  sf::Font *FetchFont(const std::string &filename);
  std::optional<sf::Music> FetchMusic(const std::string &filename) const;
  LoadedResources Loaded() const; // consulta para las herramientas: no carga nada
};
