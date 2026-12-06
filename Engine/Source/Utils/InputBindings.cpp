#include "Utils/InputBindings.h"

#include "SFML/Window/Joystick.hpp"

#include <algorithm>
#include <cmath>

namespace {
  constexpr std::array<int, 12> DIRECT = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}; // PlayStation y genérico: el físico n es el lógico n
  constexpr std::array<int, 12> XBOX = {2, 0, 1, 3, 4, 5, -1, -1, 6, 7, 8, 9}; // sus gatillos son un eje
  // constexpr unsigned int SONY_VENDOR = 0x054C;
  constexpr unsigned int MICROSOFT_VENDOR = 0x045E;

  Input::GamepadProfile activeProfile = Input::GamepadProfile::Auto; // el que eligió el jugador; Auto: por fabricante

  std::array<int, 12> MappingOf(int id) {
    const bool valid = id >= 0 && id < static_cast<int>(sf::Joystick::Count);
    const unsigned int vendor = valid ? sf::Joystick::getIdentification(static_cast<unsigned int>(id)).vendorId : 0;
    return Input::HardwareMapping(activeProfile, vendor);
  }

  // Un número que no lo es (NaN o infinito) vuelve al valor por defecto; el resto se mete en su intervalo.
  float Bound(float value, float fallback, float low, float high) { return std::isfinite(value) ? std::clamp(value, low, high) : fallback; }
} // namespace

Input::GamepadPreferences Input::Sanitize(GamepadPreferences preferences) {
  const GamepadPreferences defaults;
  if (static_cast<unsigned int>(preferences.profile) > static_cast<unsigned int>(GamepadProfile::Generic)) {
    preferences.profile = defaults.profile;
  }
  preferences.deadzone = Bound(preferences.deadzone, defaults.deadzone, 0.f, 0.95f);
  preferences.sensitivity = Bound(preferences.sensitivity, defaults.sensitivity, 0.25f, 3.f);
  preferences.repeatDelay = Bound(preferences.repeatDelay, defaults.repeatDelay, 0.15f, 1.f);
  preferences.repeatInterval = Bound(preferences.repeatInterval, defaults.repeatInterval, 0.06f, 0.5f);
  return preferences;
}

std::array<int, 12> Input::HardwareMapping(GamepadProfile profile, unsigned int vendorId) {
  if (profile == GamepadProfile::Auto) {
    profile = vendorId == MICROSOFT_VENDOR ? GamepadProfile::Xbox : GamepadProfile::PlayStation;
  }
  return profile == GamepadProfile::Xbox ? XBOX : DIRECT;
}

void Input::SetGamepadProfile(GamepadProfile profile) { activeProfile = profile; }

Input::GamepadProfile Input::GetGamepadProfile() { return activeProfile; }

std::optional<int> Input::LogicalToHardware(GamepadButton button, int id) {
  const int value = MappingOf(id)[static_cast<std::size_t>(button)];
  return (value != -1) ? std::optional(value) : std::nullopt;
}

std::optional<GamepadButton> Input::HardwareToLogical(int button, int id) {
  const std::array<int, 12> mapping = MappingOf(id);
  for (std::size_t i = 0; i < mapping.size(); i++) {
    if (mapping[i] == button) {
      return GamepadButton(i);
    }
  }
  return std::nullopt;
}
