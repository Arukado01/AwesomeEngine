#pragma once

#include <SFML/Audio/Sound.hpp>
#include <SFML/Audio/SoundBuffer.hpp>

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/Texture.hpp>

class ScreenshotManager {
private:
  const sf::RenderWindow &window_;
  const sf::Texture *source_ = nullptr; // textura del anfitrión, o nula para la ventana
  sf::SoundBuffer soundBuffer_;
  mutable sf::Sound sound_;

public:
  ScreenshotManager(const sf::RenderWindow &window);
  void Take() const;

private:
  friend class Engine;
  void SetSource(const sf::Texture *source); // textura que se captura

  [[nodiscard]] static sf::Sound MakeSound(sf::SoundBuffer &buffer);
};
