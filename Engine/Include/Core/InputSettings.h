#pragma once
#include <nlohmann/json.hpp>

#include <optional>

#include "Utils/InputBindings.h"

inline constexpr const char *GAMEPAD_SAVE_KEY = "engine.gamepad"; // clave de Save.json con las preferencias del mando

// Preferencias del mando en formato de Save.json.
nlohmann::json ToJson(const Input::GamepadPreferences &preferences);
// Lee las preferencias del mando sin aplicarlas a medias.
std::optional<Input::GamepadPreferences> GamepadPreferencesFromJson(const nlohmann::json &json, const Input::GamepadPreferences &base = {});
