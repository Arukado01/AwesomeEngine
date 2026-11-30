#pragma once
#include <nlohmann/json.hpp>

#include <optional>

#include "Utils/InputBindings.h"

inline constexpr const char *GAMEPAD_SAVE_KEY = "engine.gamepad"; // clave de Save.json con las preferencias del mando

// Formato de Save.json: {"profile": "auto" | "xbox" | "playstation" | "generic", "deadzone": n, "sensitivity": n,
// "invertX": bool, "invertY": bool, "repeatDelay": n, "repeatInterval": n, "separateTriggers": bool}.
nlohmann::json ToJson(const Input::GamepadPreferences &preferences);
// Lo que falta se queda como en base. Vacío si el valor no es un objeto o algún campo tiene otro tipo: no se aplica a
// medias. Lo que devuelve ya está dentro de sus intervalos.
std::optional<Input::GamepadPreferences> GamepadPreferencesFromJson(const nlohmann::json &json, const Input::GamepadPreferences &base = {});
