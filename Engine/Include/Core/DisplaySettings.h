#pragma once
#include <SFML/System/Time.hpp>
#include <SFML/System/Vector2.hpp>
#include <nlohmann/json.hpp>

#include <optional>
#include <span>
#include <vector>

inline constexpr const char *DISPLAY_SAVE_KEY = "engine.display"; // clave de Save.json con el modo confirmado
inline constexpr sf::Time DISPLAY_CONFIRM_TIMEOUT = sf::seconds(10.f); // plazo para confirmar antes de revertir
inline constexpr unsigned int DISPLAY_SIZE_LIMIT = 16384; // lado máximo de una ventana o resolución
inline constexpr const char *VIDEO_SAVE_KEY = "engine.video"; // clave de Save.json para el vídeo
inline constexpr unsigned int FRAME_RATE_LIMIT_MAXIMUM = 1000; // límite máximo de FPS

// Modo de pantalla que se aplica, confirma y guarda.
struct DisplayMode {
  bool fullscreen = false; // pantalla completa o ventana
  sf::Vector2u windowedSize{}; // tamaño en ventana, 0 para el de diseño o el último
  sf::Vector2u fullscreenSize{}; // resolución en pantalla completa, 0 para la del escritorio
  bool maximized = false; // ventana maximizada
  bool borderless = false; // ventana sin bordes del tamaño del escritorio

  bool operator==(const DisplayMode &) const = default;
};

// Modo de pantalla en formato de Save.json.
nlohmann::json ToJson(DisplayMode mode);
std::optional<DisplayMode> DisplayModeFromJson(const nlohmann::json &json); // vacío si falta o tiene otro formato

// Ritmo de la ventana elegido por el jugador, sin confirmación.
struct VideoSettings {
  bool verticalSync = false; // espera a la pantalla en cada cuadro
  std::optional<unsigned int> frameRateLimit{}; // límite elegido, vacío para el del proyecto y 0 sin límite

  bool operator==(const VideoSettings &) const = default;
};

// Ajustes de vídeo en formato de Save.json.
nlohmann::json ToJson(VideoSettings settings);
std::optional<VideoSettings> VideoSettingsFromJson(const nlohmann::json &json); // vacío si falta o tiene otro formato
// Límite de FPS efectivo, ninguno con sincronización vertical.
unsigned int EffectiveFrameRateLimit(const VideoSettings &settings, unsigned int project);

// Tamaños de ventana que caben en el escritorio, de menor a mayor.
std::vector<sf::Vector2u> WindowedResolutions(sf::Vector2u desktop, sf::Vector2u design, sf::Vector2u minimum);
// Resoluciones de pantalla completa, de menor a mayor.
std::vector<sf::Vector2u> FullscreenResolutions(std::span<const sf::Vector2u> system, sf::Vector2u desktop, sf::Vector2u minimum);
// Ajusta un modo pedido a lo que se puede aplicar.
DisplayMode SanitizeDisplayMode(DisplayMode mode, std::span<const sf::Vector2u> fullscreen, sf::Vector2u minimum);

// Cambio de pantalla a prueba, que se revierte si no se confirma.
class DisplayConfirmation {
private:
  struct Pending {
    DisplayMode previous; // último modo confirmado
    DisplayMode requested; // modo aplicado a prueba
    sf::Time deadline; // instante del reloj real en que vence
  };

  std::optional<Pending> pending_;

public:
  // Empieza la prueba y conserva el último modo confirmado.
  void Request(DisplayMode previous, DisplayMode requested, sf::Time now, sf::Time timeout = DISPLAY_CONFIRM_TIMEOUT);
  bool IsPending() const { return pending_.has_value(); }
  sf::Time Remaining(sf::Time now) const; // cero si no hay nada pendiente o ya venció

  std::optional<DisplayMode> Confirm(); // modo que se queda y hay que guardar
  std::optional<DisplayMode> Cancel(); // modo anterior que hay que volver a aplicar
  std::optional<DisplayMode> Expire(sf::Time now); // como Cancel, pero solo si el plazo ya venció
};
