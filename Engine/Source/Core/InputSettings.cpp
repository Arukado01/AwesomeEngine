#include "Core/InputSettings.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace {
  constexpr std::array<std::string_view, 4> PROFILES = {"auto", "xbox", "playstation", "generic"}; // en el orden de GamepadProfile
} // namespace

nlohmann::json ToJson(const Input::GamepadPreferences &preferences) {
  return {{"profile", std::string(PROFILES[static_cast<std::size_t>(preferences.profile)])},
          {"deadzone", preferences.deadzone},
          {"sensitivity", preferences.sensitivity},
          {"invertX", preferences.invertX},
          {"invertY", preferences.invertY},
          {"repeatDelay", preferences.repeatDelay},
          {"repeatInterval", preferences.repeatInterval},
          {"separateTriggers", preferences.separateTriggers}};
}

std::optional<Input::GamepadPreferences> GamepadPreferencesFromJson(const nlohmann::json &json, const Input::GamepadPreferences &base) {
  if (!json.is_object()) {
    return std::nullopt;
  }
  Input::GamepadPreferences preferences = base;

  if (const auto profile = json.find("profile"); profile != json.end()) {
    if (!profile->is_string()) {
      return std::nullopt;
    }
    const auto name = profile->get<std::string>();
    const auto found = std::ranges::find(PROFILES, name);
    if (found == PROFILES.end()) {
      return std::nullopt;
    }
    preferences.profile = static_cast<Input::GamepadProfile>(found - PROFILES.begin());
  }

  const std::pair<const char *, float *> numbers[] = {{"deadzone", &preferences.deadzone},
                                                      {"sensitivity", &preferences.sensitivity},
                                                      {"repeatDelay", &preferences.repeatDelay},
                                                      {"repeatInterval", &preferences.repeatInterval}};
  for (const auto &[key, target] : numbers) {
    if (const auto value = json.find(key); value != json.end()) {
      if (!value->is_number()) {
        return std::nullopt;
      }
      *target = value->get<float>();
    }
  }

  const std::pair<const char *, bool *> flags[] = {{"invertX", &preferences.invertX},
                                                   {"invertY", &preferences.invertY},
                                                   {"separateTriggers", &preferences.separateTriggers}};
  for (const auto &[key, target] : flags) {
    if (const auto value = json.find(key); value != json.end()) {
      if (!value->is_boolean()) {
        return std::nullopt;
      }
      *target = value->get<bool>();
    }
  }
  return Input::Sanitize(preferences);
}
