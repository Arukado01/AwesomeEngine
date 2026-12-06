#pragma once
#include <SFML/Window.hpp>
#include <array>
#include <optional>
#include <variant>

enum class GamepadButton {
  West,
  South,
  East,
  North,
  L1,
  R1,
  L2,
  R2,
  Select,
  Start,
  L3,
  R3
};

namespace Input {
  struct Keyboard {
    sf::Keyboard::Scan key;
  };
  struct Mouse {
    sf::Mouse::Button button;
  };
  struct Gamepad {
    GamepadButton button;
    int id = 0;
  };
  struct Axis {
    sf::Joystick::Axis axis;
    float threshold = 0.5f;
    int id = 0;
  };

  using Binding = std::variant<Keyboard, Mouse, Gamepad, Axis>;

  // Con qué se dio la última orden: una escena lo usa para enseñar las ayudas del teclado o las del mando.
  enum class Device {
    KeyboardMouse,
    Gamepad
  };

  // Disposición de los botones del mando.
  enum class GamepadProfile {
    Auto, // la decide el fabricante del mando, como siempre
    Xbox, // A abajo; los gatillos son un eje, no botones
    PlayStation, // cruz abajo; L2 y R2 son botones
    Generic // sin traducir: el botón físico n es el lógico n
  };

  // Cómo quiere el jugador su mando. Los valores por defecto dejan el motor como siempre.
  struct GamepadPreferences {
    GamepadProfile profile = GamepadProfile::Auto;
    float deadzone = 0.1f; // recorrido de la palanca que no cuenta, de 0 a 0.95
    float sensitivity = 1.f; // multiplica la velocidad del cursor y acelera la repetición, de 0.25 a 3
    bool invertX = false; // la palanca izquierda al revés en horizontal
    bool invertY = false; // y en vertical
    float repeatDelay = 0.32f; // segundos con una dirección mantenida antes de la primera repetición
    float repeatInterval = 0.12f; // segundos entre repeticiones
    bool separateTriggers = false; // L2 y R2 en dos ejes (Z y R) en lugar de compartir Z, uno hacia cada lado

    bool operator==(const GamepadPreferences &) const = default;
  };

  GamepadPreferences Sanitize(GamepadPreferences preferences); // cada valor, dentro de su intervalo; lo que no es un número vuelve al valor por defecto

  // Botón físico de cada botón lógico con ese perfil; -1: no es un botón. Auto elige por el fabricante del mando.
  std::array<int, 12> HardwareMapping(GamepadProfile profile, unsigned int vendorId);
  void SetGamepadProfile(GamepadProfile profile); // perfil con el que todo el motor traduce los botones: entrada, GUI y atajos
  GamepadProfile GetGamepadProfile();

  std::optional<int> LogicalToHardware(GamepadButton button, int id);
  std::optional<GamepadButton> HardwareToLogical(int button, int id);
} // namespace Input
