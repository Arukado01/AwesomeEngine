#include "Core/EngineHost.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace {
  // Índice de la tecla en el conjunto de pulsadas; vacío si SFML no le dio código.
  std::optional<std::size_t> KeyIndex(sf::Keyboard::Scan scancode) {
    const int code = static_cast<int>(scancode);
    if (code < 0 || code >= static_cast<int>(sf::Keyboard::ScancodeCount)) {
      return std::nullopt;
    }
    return static_cast<std::size_t>(code);
  }
} // namespace

std::string ResolveFirstScene(std::string_view hostScene, std::string_view projectScene, std::span<const std::string> registered) {
  const std::string_view wanted = hostScene.empty() ? projectScene : hostScene;
  const bool known = std::ranges::find(registered, wanted) != registered.end();
  return known ? std::string(wanted) : std::string("Menu");
}

sf::Event ToTargetCoordinates(const sf::Event &event, sf::Vector2i origin) {
  if (const auto *moved = event.getIf<sf::Event::MouseMoved>()) {
    return sf::Event::MouseMoved{moved->position - origin};
  }
  if (const auto *pressed = event.getIf<sf::Event::MouseButtonPressed>()) {
    return sf::Event::MouseButtonPressed{pressed->button, pressed->position - origin};
  }
  if (const auto *released = event.getIf<sf::Event::MouseButtonReleased>()) {
    return sf::Event::MouseButtonReleased{released->button, released->position - origin};
  }
  if (const auto *wheel = event.getIf<sf::Event::MouseWheelScrolled>()) {
    return sf::Event::MouseWheelScrolled{wheel->wheel, wheel->delta, wheel->position - origin};
  }
  if (const auto *began = event.getIf<sf::Event::TouchBegan>()) {
    return sf::Event::TouchBegan{began->finger, began->position - origin};
  }
  if (const auto *touched = event.getIf<sf::Event::TouchMoved>()) {
    return sf::Event::TouchMoved{touched->finger, touched->position - origin};
  }
  if (const auto *ended = event.getIf<sf::Event::TouchEnded>()) {
    return sf::Event::TouchEnded{ended->finger, ended->position - origin};
  }
  return event;
}

bool KeyRepeatFilter::Accept(const sf::Event &event) {
  if (const auto *pressed = event.getIf<sf::Event::KeyPressed>()) {
    const auto index = KeyIndex(pressed->scancode);
    if (index && down_.test(*index)) {
      dropText_ = true; // Windows traduce la repetición en un carácter que llega justo detrás
      return false;
    }
    if (index) {
      down_.set(*index);
    }
    dropText_ = false;
    return true; // una tecla sin código no se puede seguir: pasa siempre
  }
  if (event.is<sf::Event::TextEntered>()) {
    return !std::exchange(dropText_, false);
  }

  dropText_ = false;
  if (const auto *released = event.getIf<sf::Event::KeyReleased>()) {
    if (const auto index = KeyIndex(released->scancode)) {
      down_.reset(*index);
    }
  }
  return true;
}

void KeyRepeatFilter::Reset() {
  down_.reset();
  dropText_ = false;
}

PauseState ResolvePause(bool modalOpen, bool gameFocus, PlaybackState playback, bool pauseWithoutFocus) {
  const bool scene = modalOpen || playback != PlaybackState::Playing || (!gameFocus && pauseWithoutFocus);
  return {scene, scene || !gameFocus};
}

void Playback::Play() {
  state_ = PlaybackState::Playing;
  pendingSteps_ = 0;
}

void Playback::Pause() {
  if (state_ == PlaybackState::Playing) {
    state_ = PlaybackState::Paused;
  }
}

void Playback::Stop() {
  state_ = PlaybackState::Stopped;
  pendingSteps_ = 0;
}

void Playback::Step() {
  state_ = PlaybackState::Paused;
  ++pendingSteps_;
}

bool Playback::TakeStep() {
  if (pendingSteps_ == 0) {
    return false;
  }
  --pendingSteps_;
  return true;
}

sf::Time Playback::StepDelta(unsigned int frameRateLimit, sf::Time maximumDelta) {
  const unsigned int framesPerSecond = frameRateLimit > 0 ? frameRateLimit : 60;
  return std::min(sf::seconds(1.f / static_cast<float>(framesPerSecond)), maximumDelta);
}
