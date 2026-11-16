#pragma once

#include <SFML/Audio/Sound.hpp>
#include <SFML/Audio/SoundBuffer.hpp>

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/Texture.hpp>

class ScreenshotManager {
private:
  const sf::RenderWindow &window_;
  const sf::Texture *source_ = nullptr; // textura donde se compone el juego para un anfitrión; nula: se captura la ventana
  sf::SoundBuffer soundBuffer_;
  mutable sf::Sound sound_;

public:
  ScreenshotManager(const sf::RenderWindow &window);
  void Take() const;

private:
  friend class Engine;
  void SetSource(const sf::Texture *source); // el motor la fija al crearse si compone en una textura

  [[nodiscard]] static sf::Sound MakeSound(sf::SoundBuffer &buffer);
};
