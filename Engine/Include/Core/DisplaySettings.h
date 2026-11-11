#pragma once
#include <SFML/System/Time.hpp>
#include <nlohmann/json.hpp>

#include <optional>

inline constexpr const char *DISPLAY_SAVE_KEY = "engine.display"; // clave de Save.json con el modo confirmado
inline constexpr sf::Time DISPLAY_CONFIRM_TIMEOUT = sf::seconds(10.f); // plazo para confirmar antes de revertir

// Modo de pantalla que se aplica, se confirma y se guarda.
struct DisplayMode {
  bool fullscreen = false; // true: pantalla completa del escritorio; false: ventana

  bool operator==(const DisplayMode &) const = default;
};

nlohmann::json ToJson(DisplayMode mode); // formato de Save.json: {"fullscreen": bool}
std::optional<DisplayMode> DisplayModeFromJson(const nlohmann::json &json); // vacío si falta o tiene otro formato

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
