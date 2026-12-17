#pragma once
#include <SFML/System/Time.hpp>
#include <SFML/System/Vector2.hpp>
#include <nlohmann/json.hpp>

#include <optional>
#include <span>
#include <vector>

inline constexpr const char *DISPLAY_SAVE_KEY = "engine.display"; // clave de Save.json con el modo confirmado
inline constexpr sf::Time DISPLAY_CONFIRM_TIMEOUT = sf::seconds(10.f); // plazo para confirmar antes de revertir
inline constexpr unsigned int DISPLAY_SIZE_LIMIT = 16384; // lado más grande que se admite para una ventana o una resolución
inline constexpr const char *VIDEO_SAVE_KEY = "engine.video"; // clave de Save.json con la sincronización vertical y el límite de FPS elegidos
inline constexpr unsigned int FRAME_RATE_LIMIT_MAXIMUM = 1000; // el límite de FPS más alto que se admite, como en Config.json

// Modo de pantalla que se aplica, se confirma y se guarda. Un tamaño a cero no dice nada: vale el que ya había.
struct DisplayMode {
  bool fullscreen = false; // true: pantalla completa; false: ventana
  sf::Vector2u windowedSize{}; // tamaño de la ventana; cero: el de diseño o el último que tuvo
  sf::Vector2u fullscreenSize{}; // resolución de la pantalla completa; cero: la del escritorio
  bool maximized = false; // la ventana ocupa todo el escritorio; solo cuenta en ventana
  bool borderless = false; // ventana sin bordes del tamaño del escritorio, en su esquina; solo cuenta en ventana

  bool operator==(const DisplayMode &) const = default;
};

// Formato de Save.json: {"fullscreen": bool} y, solo si dicen algo, "windowed": [ancho, alto], "fullscreenSize": [ancho, alto], "maximized": true y "borderless": true.
nlohmann::json ToJson(DisplayMode mode);
std::optional<DisplayMode> DisplayModeFromJson(const nlohmann::json &json); // vacío si falta o tiene otro formato

// El ritmo de la ventana que elige el jugador: se aplica al momento, sin pregunta, porque no puede dejarla sin imagen.
struct VideoSettings {
  bool verticalSync = false; // cada cuadro espera a la pantalla; con ella no se aplica ningún límite de FPS
  std::optional<unsigned int> frameRateLimit{}; // el límite elegido; vacío: el del proyecto (Config.json); 0: sin límite

  bool operator==(const VideoSettings &) const = default;
};

// Formato de Save.json: {"verticalSync": bool} y, si se eligió, "frameRateLimit": un entero de 0 a 1000.
nlohmann::json ToJson(VideoSettings settings);
std::optional<VideoSettings> VideoSettingsFromJson(const nlohmann::json &json); // vacío si falta o tiene otro formato
// El límite de FPS que se pone a la ventana: el elegido o el del proyecto, y ninguno con la sincronización vertical, porque no se mezclan.
unsigned int EffectiveFrameRateLimit(const VideoSettings &settings, unsigned int project);

// Tamaños de ventana que se ofrecen: los habituales que caben en el escritorio, el de diseño y el del escritorio, de menor a mayor.
std::vector<sf::Vector2u> WindowedResolutions(sf::Vector2u desktop, sf::Vector2u design, sf::Vector2u minimum);
// Resoluciones de pantalla completa: las del sistema que llegan al mínimo, sin repetir, más la del escritorio, de menor a mayor.
std::vector<sf::Vector2u> FullscreenResolutions(std::span<const sf::Vector2u> system, sf::Vector2u desktop, sf::Vector2u minimum);
// Deja un modo pedido en algo que se puede aplicar: la ventana, entre el mínimo y el límite; la pantalla completa, en una
// resolución de la lista o, si no está, la del escritorio; sin maximizar en pantalla completa; y sin bordes solo en ventana, sin maximizar.
DisplayMode SanitizeDisplayMode(DisplayMode mode, std::span<const sf::Vector2u> fullscreen, sf::Vector2u minimum);

// Cambio de pantalla a prueba: si no se confirma antes del plazo, medido en reloj real, vuelve el modo anterior.
class DisplayConfirmation {
private:
  struct Pending {
    DisplayMode previous; // último modo confirmado: el que vuelve al cancelar o vencer
    DisplayMode requested; // modo aplicado a prueba
    sf::Time deadline; // instante del reloj real en que vence
  };

  std::optional<Pending> pending_;

public:
  // Empieza la prueba; si ya había una, se conserva su modo anterior porque es el último confirmado.
  void Request(DisplayMode previous, DisplayMode requested, sf::Time now, sf::Time timeout = DISPLAY_CONFIRM_TIMEOUT);
  bool IsPending() const { return pending_.has_value(); }
  sf::Time Remaining(sf::Time now) const; // cero si no hay nada pendiente o ya venció

  std::optional<DisplayMode> Confirm(); // modo que se queda y hay que guardar
  std::optional<DisplayMode> Cancel(); // modo anterior que hay que volver a aplicar
  std::optional<DisplayMode> Expire(sf::Time now); // como Cancel, pero solo si el plazo ya venció
};
