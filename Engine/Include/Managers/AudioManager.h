#pragma once
#include "Managers/AudioGroup.h"
#include <SFML/System/Vector3.hpp>
#include <cstddef>

// Lo que suena ahora, contado para las herramientas (Docs 12 §7).
struct AudioStats {
  std::size_t groups = 0; // grupos de escenas que siguen vivos
  std::size_t sources = 0; // fuentes registradas en esos grupos
  std::size_t playing = 0; // las que suenan ahora
  std::size_t paused = 0; // las que están en pausa, por su grupo o por la escena
};

class AudioManager {
private:
  std::shared_ptr<AudioGroup::MixerState> mixer_ = std::make_shared<AudioGroup::MixerState>();

public:
  AudioGroup CreateGroup() const;
  AudioStats Stats() const; // consulta para las herramientas: recorre los grupos vivos sin cambiarlos
  void SetChannelVolume(AudioChannel channel, float volume);
  float GetChannelVolume(AudioChannel channel) const;
  void SetGlobalVolume(float volume);
  float GetGlobalVolume() const;

  void SetListenerPosition(sf::Vector3f position);
  sf::Vector3f GetListenerPosition() const;

  void SetListenerDirection(sf::Vector3f direction);
  sf::Vector3f GetListenerDirection() const;
};
