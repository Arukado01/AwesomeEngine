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

  // Último dispositivo usado, para las ayudas.
  enum class Device {
    KeyboardMouse,
    Gamepad
  };

  // Disposición de los botones del mando.
  enum class GamepadProfile {
    Auto, // la decide el fabricante del mando, como siempre
    Xbox, // A abajo, gatillos como eje
    PlayStation, // cruz abajo, L2 y R2 como botones
    Generic // sin traducir
  };

  // Preferencias del mando del jugador.
  struct GamepadPreferences {
    GamepadProfile profile = GamepadProfile::Auto;
    float deadzone = 0.1f; // zona muerta, de 0 a 0.95
    float sensitivity = 1.f; // velocidad del cursor, de 0.25 a 3
    bool invertX = false; // la palanca izquierda al revés en horizontal
    bool invertY = false; // y en vertical
    float repeatDelay = 0.32f; // segundos con una dirección mantenida antes de la primera repetición
    float repeatInterval = 0.12f; // segundos entre repeticiones
    bool separateTriggers = false; // L2 y R2 en ejes separados

    bool operator==(const GamepadPreferences &) const = default;
  };

  GamepadPreferences Sanitize(GamepadPreferences preferences); // ajusta cada valor a su intervalo

  // Botón físico de cada botón lógico según el perfil.
  std::array<int, 12> HardwareMapping(GamepadProfile profile, unsigned int vendorId);
  void SetGamepadProfile(GamepadProfile profile); // perfil de botones de todo el motor
  GamepadProfile GetGamepadProfile();

  std::optional<int> LogicalToHardware(GamepadButton button, int id);
  std::optional<GamepadButton> HardwareToLogical(int button, int id);
} // namespace Input
