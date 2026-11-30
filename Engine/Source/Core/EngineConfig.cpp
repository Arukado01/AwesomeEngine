#include "Core/EngineConfig.h"

#include <nlohmann/json.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <fstream>
#include <optional>
#include <sstream>
#include <string_view>

namespace {
  constexpr std::string_view CONFIG_PATH = "Content/Config.json";

  // Cada mensaje dice archivo, campo y causa: lo necesario para arreglarlo sin depurar.
  void Report(std::vector<std::string> &issues, std::string_view field, std::string_view cause) {
    issues.push_back(std::format("{}: field '{}' {}; using the default value", CONFIG_PATH, field, cause));
  }

  // Devuelve el campo si existe; si falta y es obligatorio, lo anota.
  const nlohmann::json *Find(const nlohmann::json &json, std::string_view field, bool required,
                             std::vector<std::string> &issues) {
    const auto found = json.find(field);
    if (found == json.end()) {
      if (required) {
        Report(issues, field, "is missing");
      }
      return nullptr;
    }
    return &*found;
  }

  void ReadString(const nlohmann::json &json, std::string_view field, std::string &target,
                  std::vector<std::string> &issues) {
    if (const auto *value = Find(json, field, true, issues)) {
      if (value->is_string()) {
        target = value->get<std::string>();
      } else {
        Report(issues, field, std::format("must be a string (found {})", value->type_name()));
      }
    }
  }

  void ReadBool(const nlohmann::json &json, std::string_view field, bool &target, std::vector<std::string> &issues) {
    if (const auto *value = Find(json, field, true, issues)) {
      if (value->is_boolean()) {
        target = value->get<bool>();
      } else {
        Report(issues, field, std::format("must be true or false (found {})", value->type_name()));
      }
    }
  }

  // Número finito dentro de [min, max]; si no, se anota y el destino conserva su valor por defecto.
  std::optional<double> ReadNumber(const nlohmann::json &json, std::string_view field, double min, double max,
                                   bool required, std::vector<std::string> &issues) {
    const auto *value = Find(json, field, required, issues);
    if (!value) {
      return std::nullopt;
    }
    if (!value->is_number()) {
      Report(issues, field, std::format("must be a number (found {})", value->type_name()));
      return std::nullopt;
    }
    const double number = value->get<double>();
    if (!std::isfinite(number) || number < min || number > max) {
      Report(issues, field, std::format("must be between {} and {} (found {})", min, max, number));
      return std::nullopt;
    }
    return number;
  }

  // Lista fija de números, como [ancho, alto] o [rojo, verde, azul].
  template <std::size_t N>
  std::optional<std::array<double, N>> ReadNumbers(const nlohmann::json &json, std::string_view field, double min,
                                                   double max, std::vector<std::string> &issues, bool required = true) {
    const auto *value = Find(json, field, required, issues);
    if (!value) {
      return std::nullopt;
    }
    if (!value->is_array() || value->size() != N) {
      Report(issues, field, std::format("must be a list of {} numbers", N));
      return std::nullopt;
    }
    std::array<double, N> numbers{};
    for (std::size_t i = 0; i < N; ++i) {
      const auto &item = (*value)[i];
      const double number = item.is_number() ? item.get<double>() : NAN;
      if (!std::isfinite(number) || number < min || number > max) {
        Report(issues, std::format("{}[{}]", field, i), std::format("must be a number between {} and {}", min, max));
        return std::nullopt;
      }
      numbers[i] = number;
    }
    return numbers;
  }

  // Un juego mal escrito se omite y se anota; los demás se cargan.
  void ReadGames(const nlohmann::json &json, std::vector<GameEntry> &games, std::vector<std::string> &issues) {
    const auto list = json.find("games");
    if (list == json.end()) {
      return; // opcional: sin lista, el menú queda vacío pero el motor arranca
    }
    if (!list->is_array()) {
      Report(issues, "games", "must be a list");
      return;
    }

    for (std::size_t i = 0; i < list->size(); ++i) {
      const auto &entry = (*list)[i];
      GameEntry game;
      std::string_view invalid;
      const std::array<std::pair<const char *, std::string *>, 3> fields = {
          {{"name", &game.name}, {"title", &game.title}, {"controls", &game.controls}}};
      for (const auto &[key, target] : fields) {
        const auto value = entry.is_object() ? entry.find(key) : entry.end();
        if (!entry.is_object() || value == entry.end() || !value->is_string()) {
          invalid = key;
          break;
        }
        *target = value->get<std::string>();
      }
      if (!invalid.empty()) {
        issues.push_back(std::format("{}: field 'games[{}].{}' must be a string; game skipped", CONFIG_PATH, i, invalid));
        continue;
      }
      games.push_back(std::move(game));
    }
  }
} // namespace

EngineConfig::EngineConfig() {
  ReadFile();
  configuredGames = games.size();
  // Los juegos de los proyectos generados van detrás de los de Config.json, aunque el archivo falle.
  GeneratedProjects::AppendMenuEntries(games);
}

// El mismo texto da los mismos valores y diagnósticos que leería el motor al arrancar desde ese archivo.
EngineConfig EngineConfig::Parse(std::string_view text) {
  EngineConfig config{Unread{}};
  std::istringstream input{std::string(text)};
  config.Read(input);
  config.configuredGames = config.games.size();
  return config;
}

void EngineConfig::ReadFile() {
  std::ifstream file{std::string(CONFIG_PATH)};
  if (!file) {
    issues.push_back(std::format("{}: cannot open the file; using default settings", CONFIG_PATH));
    return;
  }
  Read(file);
}

void EngineConfig::Read(std::istream &input) {
  nlohmann::json json;
  try {
    json = nlohmann::json::parse(input);
  } catch (const nlohmann::json::parse_error &cause) {
    issues.push_back(std::format("{}: invalid JSON ({}); using default settings", CONFIG_PATH, cause.what()));
    return;
  }
  if (!json.is_object()) {
    issues.push_back(std::format("{}: expected a JSON object; using default settings", CONFIG_PATH));
    return;
  }

  ReadString(json, "windowTitle", windowTitle, issues);
  if (const auto size = ReadNumbers<2>(json, "windowSize", 1, 16384, issues)) {
    windowSize = {static_cast<float>((*size)[0]), static_cast<float>((*size)[1])};
  }
  minimumWindowSize = sf::Vector2u(windowSize) / 2u; // sin declararlo, el de siempre: la mitad del tamaño de diseño
  if (const auto minimum = ReadNumbers<2>(json, "minimumWindowSize", 1, 16384, issues, false)) {
    // Opcional: un proyecto cuya interfaz no cabe en la mitad de su diseño pide un mínimo mayor.
    if ((*minimum)[0] <= windowSize.x && (*minimum)[1] <= windowSize.y) {
      minimumWindowSize = {static_cast<unsigned int>(std::lround((*minimum)[0])), static_cast<unsigned int>(std::lround((*minimum)[1]))};
    } else {
      Report(issues, "minimumWindowSize", "must not be larger than windowSize");
    }
  }
  if (const auto *limit = Find(json, "frameRateLimit", false, issues)) {
    // Entero no negativo: 0 desactiva el límite de SFML.
    if (limit->is_number_unsigned() && limit->get<std::uint64_t>() <= 1000) {
      frameRateLimit = limit->get<unsigned int>();
    } else {
      Report(issues, "frameRateLimit", "must be a whole number between 0 and 1000");
    }
  }
  ReadBool(json, "disableSfmlLogs", disableSfmlLogs, issues);
  if (const auto seconds = ReadNumber(json, "maximumDeltaTime", 0.001, 1.0, true, issues)) {
    maximumDeltaTime = sf::seconds(static_cast<float>(*seconds));
  }
  if (const auto volume = ReadNumber(json, "globalVolume", 0.0, 100.0, true, issues)) {
    globalVolume = static_cast<float>(*volume);
  }
  if (const auto color = ReadNumbers<3>(json, "backgroundColor", 0, 255, issues)) {
    backgroundColor = {static_cast<std::uint8_t>((*color)[0]), static_cast<std::uint8_t>((*color)[1]),
                       static_cast<std::uint8_t>((*color)[2])};
  }
  if (const auto size = ReadNumber(json, "cursorSize", 1.0, 512.0, false, issues)) {
    cursorSize = static_cast<float>(*size);
  }
  if (const auto speed = ReadNumber(json, "cursorSpeed", 0.0, 100000.0, true, issues)) {
    cursorSpeed = static_cast<float>(*speed);
  }
  if (const auto deadzone = ReadNumber(json, "joystickDeadzone", 0.0, 1.0, true, issues)) {
    joystickDeadzone = static_cast<float>(*deadzone);
  }
  if (const auto *scene = Find(json, "firstScene", false, issues)) {
    // Opcional: un proyecto que abre en su propia portada la nombra aquí; si falta, el menú del motor.
    if (scene->is_string() && !scene->get_ref<const std::string &>().empty()) {
      firstScene = scene->get<std::string>();
    } else {
      Report(issues, "firstScene", std::format("must be the name of a scene (found {})", scene->is_string() ? "an empty string" : scene->type_name()));
    }
  }
  ReadGames(json, games, issues);
}
