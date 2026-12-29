// Copyright (c) 2026 Carlos Cortina

#pragma once
#include <SFML/Audio/Music.hpp>
#include <SFML/Audio/SoundBuffer.hpp>
#include <SFML/Graphics/Font.hpp>
#include <SFML/Graphics/Texture.hpp>

#include <optional>
#include <memory>
#include <string>
#include <unordered_map>

#include "Graphics/3D/Model.h"

class ResourceManager {
private:
  std::unordered_map<std::string, sf::Texture> textures_;
  std::unordered_map<std::string, std::shared_ptr<sf::SoundBuffer>> sounds_;
  std::unordered_map<std::string, sf::Font> fonts_;
  std::unordered_map<std::string, Model> models_;

public:
  sf::Texture *FetchTexture(const std::string &filename);
  sf::SoundBuffer *FetchSound(const std::string &filename);
  std::shared_ptr<sf::SoundBuffer> AcquireSound(const std::string &filename);
  sf::Font *FetchFont(const std::string &filename);
  Model *FetchModel(const std::string &filename);
  std::optional<sf::Music> FetchMusic(const std::string &filename) const;
};
