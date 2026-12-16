#include "Core/InputSettings.h"
#include "Managers/InputManager.h"
#include "TestSupport.h"

#include <cmath>
#include <initializer_list>
#include <map>
#include <set>
#include <utility>
#include <variant>

namespace {
  using Key = sf::Keyboard::Scan;

  // Acciones de prueba: el gestor solo ve enteros.
  enum Action { Jump, Move, Click, Right, Left, Other };

  // Doble del hardware: cada prueba decide qué está pulsado sin tocar el teclado, el ratón ni el mando reales.
  class FakeDevice final : public InputDevice {
  public:
    std::set<Key> keys; // teclas pulsadas ahora
    std::set<sf::Mouse::Button> mouse; // botones del ratón pulsados ahora
    std::set<std::pair<unsigned int, unsigned int>> buttons; // (mando, botón físico) pulsados ahora
    std::map<std::pair<unsigned int, sf::Joystick::Axis>, float> axes; // posición de cada eje entre -100 y 100
    std::set<unsigned int> connected; // mandos conectados; las pruebas de botones y ejes no lo necesitan
    std::map<std::pair<unsigned int, bool>, float> triggers; // (mando, izquierdo) leídos aparte, de 0 a 100, como XInput; sin valor, el sistema no los da

    bool JoystickConnected(unsigned int id) const override { return connected.contains(id); }
    std::optional<float> Trigger(unsigned int id, bool left) const override {
      const auto found = triggers.find({id, left});
      return found != triggers.end() ? std::optional<float>(found->second) : std::nullopt;
    }
    bool KeyDown(Key key) const override { return keys.contains(key); }
    bool MouseDown(sf::Mouse::Button button) const override { return mouse.contains(button); }
    bool JoystickDown(unsigned int id, unsigned int button) const override { return buttons.contains({id, button}); }
    float JoystickAxis(unsigned int id, sf::Joystick::Axis axis) const override {
      const auto found = axes.find({id, axis});
      return found != axes.end() ? found->second : 0.f; // un eje sin valor está en reposo
    }
  };

  // Reproduce un frame del motor: empezar, repartir los eventos y calcular los flancos. seconds es lo que dura el frame.
  void Frame(InputManager &input, std::initializer_list<sf::Event> events = {}, float seconds = 0.f) {
    input.BeginFrame();
    for (const sf::Event &event : events) {
      input.ProcessEvent(event);
    }
    input.Update(seconds);
  }

  sf::Event PressKey(Key key) { return sf::Event::KeyPressed{.scancode = key}; }
  sf::Event ReleaseKey(Key key) { return sf::Event::KeyReleased{.scancode = key}; }
  sf::Event PressMouse(sf::Mouse::Button button) { return sf::Event::MouseButtonPressed{.button = button, .position = {}}; }
  sf::Event ReleaseMouse(sf::Mouse::Button button) { return sf::Event::MouseButtonReleased{.button = button, .position = {}}; }
  sf::Event PressPad(unsigned int id, unsigned int button) { return sf::Event::JoystickButtonPressed{.joystickId = id, .button = button}; }
  sf::Event ReleasePad(unsigned int id, unsigned int button) { return sf::Event::JoystickButtonReleased{.joystickId = id, .button = button}; }
  sf::Event MovePad(unsigned int id, sf::Joystick::Axis axis, float position) { return sf::Event::JoystickMoved{.joystickId = id, .axis = axis, .position = position}; }
  sf::Event Scroll(sf::Mouse::Wheel wheel, float delta) { return sf::Event::MouseWheelScrolled{.wheel = wheel, .delta = delta, .position = {}}; }
} // namespace

int main() {
  // Sin ventana SFML no actualiza los mandos: el mapeo es el de por defecto y la prueba es determinista.
  EXPECT_TRUE(Input::LogicalToHardware(GamepadButton::South, 0) == 1);

  // 1. Pressed conserva su significado: nivel actual de cualquiera de los controles enlazados.
  {
    FakeDevice device;
    InputManager input(device);
    input.Bind(Jump, Input::Keyboard{Key::W});
    input.Bind(Jump, Input::Keyboard{Key::Up});

    EXPECT_FALSE(input.Pressed(Jump));
    device.keys.insert(Key::Up);
    EXPECT_TRUE(input.Pressed(Jump));
    EXPECT_FALSE(input.Pressed(Other)); // una acción sin bindings nunca está pulsada
  }

  // 2. Mantener pulsado dispara un solo flanco; soltar dispara el de salida.
  {
    FakeDevice device;
    InputManager input(device);
    input.Bind(Jump, Input::Keyboard{Key::W});

    device.keys.insert(Key::W);
    Frame(input, {PressKey(Key::W)});
    EXPECT_TRUE(input.JustPressed(Jump));
    EXPECT_FALSE(input.JustReleased(Jump));

    int edges = 0;
    for (int frame = 0; frame < 5; ++frame) {
      Frame(input);
      edges += input.JustPressed(Jump) ? 1 : 0;
      EXPECT_TRUE(input.Pressed(Jump));
    }
    EXPECT_TRUE(edges == 0);

    device.keys.erase(Key::W);
    Frame(input, {ReleaseKey(Key::W)});
    EXPECT_FALSE(input.JustPressed(Jump));
    EXPECT_TRUE(input.JustReleased(Jump));

    Frame(input);
    EXPECT_FALSE(input.JustReleased(Jump));
  }

  // 3. Pulsar y soltar entre dos frames se observa, aunque al actualizar ya no esté pulsada.
  {
    FakeDevice device;
    InputManager input(device);
    input.Bind(Jump, Input::Keyboard{Key::W});
    Frame(input);

    Frame(input, {PressKey(Key::W), ReleaseKey(Key::W)});
    EXPECT_TRUE(input.JustPressed(Jump));
    EXPECT_TRUE(input.JustReleased(Jump));
    EXPECT_FALSE(input.Pressed(Jump));

    Frame(input);
    EXPECT_FALSE(input.JustPressed(Jump));
    EXPECT_FALSE(input.JustReleased(Jump));
  }

  // 4. Varias pulsaciones en el mismo frame emiten la acción una sola vez.
  {
    FakeDevice device;
    InputManager input(device);
    input.Bind(Jump, Input::Keyboard{Key::W});
    Frame(input);

    device.keys.insert(Key::W);
    Frame(input, {PressKey(Key::W), ReleaseKey(Key::W), PressKey(Key::W)});
    EXPECT_TRUE(input.JustPressed(Jump));
    EXPECT_FALSE(input.JustReleased(Jump)); // el frame termina con W pulsada

    Frame(input);
    EXPECT_FALSE(input.JustPressed(Jump));
  }

  // 5. Con dos teclas en la acción, la segunda no repite el flanco mientras la primera sigue pulsada.
  {
    FakeDevice device;
    InputManager input(device);
    input.Bind(Move, Input::Keyboard{Key::Right});
    input.Bind(Move, Input::Keyboard{Key::D});
    Frame(input);

    device.keys.insert(Key::Right);
    Frame(input, {PressKey(Key::Right)});
    EXPECT_TRUE(input.JustPressed(Move));

    device.keys.insert(Key::D);
    Frame(input, {PressKey(Key::D)});
    EXPECT_FALSE(input.JustPressed(Move));

    device.keys.erase(Key::D);
    Frame(input, {ReleaseKey(Key::D)});
    EXPECT_FALSE(input.JustReleased(Move)); // Right sigue pulsada

    device.keys.erase(Key::Right);
    Frame(input, {ReleaseKey(Key::Right)});
    EXPECT_TRUE(input.JustReleased(Move));
  }

  // 6. Ratón y mando generan flancos con sus eventos, igual que el teclado.
  {
    FakeDevice device;
    InputManager input(device);
    input.Bind(Click, Input::Mouse{sf::Mouse::Button::Left});
    input.Bind(Jump, Input::Gamepad{GamepadButton::South});
    Frame(input);

    device.mouse.insert(sf::Mouse::Button::Left);
    Frame(input, {PressMouse(sf::Mouse::Button::Left)});
    EXPECT_TRUE(input.JustPressed(Click));
    device.mouse.clear();
    Frame(input, {ReleaseMouse(sf::Mouse::Button::Left)});
    EXPECT_TRUE(input.JustReleased(Click));

    Frame(input, {PressMouse(sf::Mouse::Button::Right)}); // otro botón no es esta acción
    EXPECT_FALSE(input.JustPressed(Click));

    Frame(input, {PressPad(1, 1)}); // el mismo botón, pero en otro mando
    EXPECT_FALSE(input.JustPressed(Jump));

    device.buttons.insert({0, 1});
    Frame(input, {PressPad(0, 1)}); // South del mando 0
    EXPECT_TRUE(input.JustPressed(Jump));
    EXPECT_TRUE(input.Pressed(Jump));
    device.buttons.clear();
    Frame(input, {ReleasePad(0, 1)});
    EXPECT_TRUE(input.JustReleased(Jump));
  }

  // 7. Desconectar el mando con el botón pulsado suelta la acción.
  {
    FakeDevice device;
    InputManager input(device);
    input.Bind(Jump, Input::Gamepad{GamepadButton::South});
    Frame(input);

    device.buttons.insert({0, 1});
    Frame(input, {PressPad(0, 1)});
    EXPECT_TRUE(input.JustPressed(Jump));

    device.buttons.clear(); // el mando desaparece sin enviar el evento de soltar
    Frame(input);
    EXPECT_TRUE(input.JustReleased(Jump));
    EXPECT_FALSE(input.Pressed(Jump));
  }

  // 8. Los ejes generan flancos al cruzar el umbral, en los dos sentidos.
  {
    FakeDevice device;
    InputManager input(device);
    input.Bind(Right, Input::Axis{sf::Joystick::Axis::X, 0.5f});
    input.Bind(Left, Input::Axis{sf::Joystick::Axis::X, -0.5f});
    float &x = device.axes[{0, sf::Joystick::Axis::X}];
    Frame(input);

    x = 50.f; // justo en el umbral todavía no cuenta
    Frame(input);
    EXPECT_FALSE(input.JustPressed(Right));

    x = 80.f;
    Frame(input);
    EXPECT_TRUE(input.JustPressed(Right));
    Frame(input);
    EXPECT_FALSE(input.JustPressed(Right));

    x = -80.f; // de un lado al otro en un solo frame
    Frame(input);
    EXPECT_TRUE(input.JustReleased(Right));
    EXPECT_TRUE(input.JustPressed(Left));

    x = 0.f;
    Frame(input);
    EXPECT_TRUE(input.JustReleased(Left));
  }

  // 9. La rueda suma los giros del frame, separa vertical y horizontal y vuelve a cero en el siguiente.
  {
    FakeDevice device;
    InputManager input(device);

    Frame(input, {Scroll(sf::Mouse::Wheel::Vertical, 1.f), Scroll(sf::Mouse::Wheel::Vertical, 2.5f),
                  Scroll(sf::Mouse::Wheel::Horizontal, -1.f)});
    EXPECT_NEAR(input.WheelDelta(), 3.5, 0.0001);
    EXPECT_NEAR(input.WheelDelta(sf::Mouse::Wheel::Horizontal), -1.0, 0.0001);

    Frame(input);
    EXPECT_NEAR(input.WheelDelta(), 0.0, 0.0001);
    EXPECT_NEAR(input.WheelDelta(sf::Mouse::Wheel::Horizontal), 0.0, 0.0001);
  }

  // 10. En pausa (menú abierto o sin foco) todo responde en neutro y lo que llega no se guarda.
  {
    FakeDevice device;
    InputManager input(device);
    input.Bind(Jump, Input::Keyboard{Key::W});
    Frame(input);

    device.keys.insert(Key::W);
    Frame(input, {PressKey(Key::W), Scroll(sf::Mouse::Wheel::Vertical, 1.f)});
    input.SetPaused(true);
    EXPECT_FALSE(input.Pressed(Jump)); // neutro aunque W siga pulsada
    EXPECT_FALSE(input.JustPressed(Jump));
    EXPECT_NEAR(input.WheelDelta(), 0.0, 0.0001);

    input.BeginFrame();
    input.ProcessEvent(ReleaseKey(Key::W)); // llegan durante la pausa...
    input.ProcessEvent(PressKey(Key::W));
    input.ProcessEvent(Scroll(sf::Mouse::Wheel::Vertical, 4.f));
    input.SetPaused(false); // ...y la pausa termina en el mismo frame
    input.Update();
    EXPECT_TRUE(input.Pressed(Jump));
    EXPECT_FALSE(input.JustPressed(Jump)); // W ya estaba pulsada: no es una pulsación nueva
    EXPECT_FALSE(input.JustReleased(Jump));
    EXPECT_NEAR(input.WheelDelta(), 0.0, 0.0001);

    device.keys.erase(Key::W);
    Frame(input, {ReleaseKey(Key::W)});
    EXPECT_TRUE(input.JustReleased(Jump));
  }

  // 11. Al volver de la pausa, una pulsación nueva sí es un flanco.
  {
    FakeDevice device;
    InputManager input(device);
    input.Bind(Jump, Input::Keyboard{Key::W});
    Frame(input);
    input.SetPaused(true);
    input.SetPaused(false);

    device.keys.insert(Key::W);
    Frame(input, {PressKey(Key::W)});
    EXPECT_TRUE(input.JustPressed(Jump));
  }

  // 12. Soltar durante la pausa no genera un flanco al volver: lo ocurrido en pausa no existe para la escena.
  {
    FakeDevice device;
    InputManager input(device);
    input.Bind(Jump, Input::Keyboard{Key::W});
    Frame(input);
    device.keys.insert(Key::W);
    Frame(input, {PressKey(Key::W)});

    input.SetPaused(true);
    device.keys.erase(Key::W); // se suelta con el menú de pausa abierto
    input.SetPaused(false);
    Frame(input);
    EXPECT_FALSE(input.JustReleased(Jump));
    EXPECT_FALSE(input.Pressed(Jump));
  }

  // 13. Repetir SetPaused con el mismo valor no borra nada: el motor lo llama al final de cada frame.
  {
    FakeDevice device;
    InputManager input(device);
    input.Bind(Jump, Input::Keyboard{Key::W});
    Frame(input);

    input.BeginFrame();
    input.ProcessEvent(PressKey(Key::W));
    input.ProcessEvent(ReleaseKey(Key::W));
    input.SetPaused(false);
    input.Update();
    EXPECT_TRUE(input.JustPressed(Jump));
  }

  // 14. Enlazar un control que ya está pulsado no genera un flanco falso.
  {
    FakeDevice device;
    InputManager input(device);
    device.keys.insert(Key::W);
    input.Bind(Jump, Input::Keyboard{Key::W});

    Frame(input);
    EXPECT_TRUE(input.Pressed(Jump));
    EXPECT_FALSE(input.JustPressed(Jump));
  }

  // 15. Clear quita bindings, flancos y rueda: la escena siguiente empieza limpia.
  {
    FakeDevice device;
    InputManager input(device);
    input.Bind(Jump, Input::Keyboard{Key::W});
    Frame(input);

    device.keys.insert(Key::W);
    Frame(input, {PressKey(Key::W), Scroll(sf::Mouse::Wheel::Vertical, 1.f)});
    input.Clear();
    EXPECT_FALSE(input.Pressed(Jump));
    EXPECT_FALSE(input.JustPressed(Jump));
    EXPECT_NEAR(input.WheelDelta(), 0.0, 0.0001);

    Frame(input, {PressKey(Key::W)});
    EXPECT_FALSE(input.JustPressed(Jump)); // W ya no pertenece a ninguna acción
  }

  // 16. Un flanco no sobrevive a un frame en que la escena no se actualiza (menú de pausa abierto).
  {
    FakeDevice device;
    InputManager input(device);
    input.Bind(Jump, Input::Keyboard{Key::W});
    Frame(input);

    Frame(input, {PressKey(Key::W), ReleaseKey(Key::W)});
    EXPECT_TRUE(input.JustPressed(Jump));
    input.BeginFrame(); // el motor empieza otro frame pero no llama a Update
    EXPECT_FALSE(input.JustPressed(Jump));
    EXPECT_FALSE(input.JustReleased(Jump));
  }

  // 17. Un control que no está enlazado no activa ninguna acción.
  {
    FakeDevice device;
    InputManager input(device);
    input.Bind(Jump, Input::Keyboard{Key::W});
    Frame(input);

    device.keys.insert(Key::S);
    Frame(input, {PressKey(Key::S)});
    EXPECT_FALSE(input.JustPressed(Jump));
    EXPECT_FALSE(input.Pressed(Jump));
  }

  // 18. El movimiento relativo del ratón se suma en el frame, vuelve a cero en el siguiente y es neutro en pausa.
  {
    FakeDevice device;
    InputManager input(device);

    Frame(input, {sf::Event::MouseMovedRaw{{3, -2}}, sf::Event::MouseMovedRaw{{4, 1}}});
    EXPECT_NEAR(input.MouseDelta().x, 7.0, 0.0001);
    EXPECT_NEAR(input.MouseDelta().y, -1.0, 0.0001);

    Frame(input);
    EXPECT_NEAR(input.MouseDelta().length(), 0.0, 0.0001);

    input.SetPaused(true);
    input.BeginFrame();
    input.ProcessEvent(sf::Event::MouseMovedRaw{{50, 50}}); // llega con el menú de pausa abierto
    input.SetPaused(false);
    input.Update();
    EXPECT_NEAR(input.MouseDelta().length(), 0.0, 0.0001);
  }

  // 19. El constructor por defecto lee el hardware real sin necesitar ventana.
  {
    InputManager input;
    input.Bind(Jump, Input::Gamepad{GamepadButton::South}); // sin ventana el mando está siempre en reposo
    input.Bind(Move, Input::Axis{sf::Joystick::Axis::X});
    Frame(input);
    EXPECT_FALSE(input.Pressed(Jump));
    EXPECT_FALSE(input.JustPressed(Jump));
    EXPECT_FALSE(input.Pressed(Move));
  }

  // 20. Consultas de las herramientas: cada control enlazado, ordenado por acción, y el estado en neutro.
  {
    FakeDevice device;
    InputManager input(device);
    input.Bind(Click, Input::Mouse{sf::Mouse::Button::Left});
    input.Bind(Jump, Input::Keyboard{Key::W});
    input.Bind(Move, Input::Axis{sf::Joystick::Axis::X, -0.5f, 1});
    input.Bind(Jump, Input::Gamepad{GamepadButton::South});

    const auto bindings = input.Bindings();
    EXPECT_TRUE(bindings.size() == 4);
    if (bindings.size() == 4) {
      EXPECT_TRUE(bindings[0].first == Jump && bindings[1].first == Jump && bindings[2].first == Move && bindings[3].first == Click);
      const bool keyAndPad = (std::holds_alternative<Input::Keyboard>(bindings[0].second) && std::holds_alternative<Input::Gamepad>(bindings[1].second)) ||
                             (std::holds_alternative<Input::Gamepad>(bindings[0].second) && std::holds_alternative<Input::Keyboard>(bindings[1].second));
      EXPECT_TRUE(keyAndPad);
      const auto *axis = std::get_if<Input::Axis>(&bindings[2].second);
      EXPECT_TRUE(axis != nullptr && axis->axis == sf::Joystick::Axis::X && axis->id == 1);
      EXPECT_TRUE(std::holds_alternative<Input::Mouse>(bindings[3].second));
    }
    EXPECT_TRUE(input.Bindings().size() == 4); // consultar no cambia nada

    EXPECT_FALSE(input.IsPaused());
    input.SetPaused(true);
    EXPECT_TRUE(input.IsPaused());
    input.SetPaused(false);
    EXPECT_FALSE(input.IsPaused());

    input.Clear(); // el cambio de escena las borra: la lista también
    EXPECT_TRUE(input.Bindings().empty());
  }

  // 21. Preferencias del mando: por defecto, las de siempre; lo que se pide se ajusta a su intervalo y la revisión solo
  //     cambia cuando cambia algo.
  {
    FakeDevice device;
    InputManager input(device);
    const Input::GamepadPreferences defaults;
    EXPECT_TRUE(input.GetGamepadPreferences() == defaults && input.GamepadPreferencesRevision() == 0);
    EXPECT_TRUE(defaults.profile == Input::GamepadProfile::Auto && !defaults.invertX && !defaults.invertY && !defaults.separateTriggers);
    EXPECT_NEAR(defaults.deadzone, 0.1, 0.0001);
    EXPECT_NEAR(defaults.sensitivity, 1.0, 0.0001);

    input.SetGamepadPreferences(defaults);
    EXPECT_TRUE(input.GamepadPreferencesRevision() == 0); // lo mismo no es un cambio

    Input::GamepadPreferences wild;
    wild.profile = static_cast<Input::GamepadProfile>(42);
    wild.deadzone = 7.f;
    wild.sensitivity = 0.f;
    wild.repeatDelay = NAN;
    wild.repeatInterval = -1.f;
    input.SetGamepadPreferences(wild);
    const Input::GamepadPreferences &kept = input.GetGamepadPreferences();
    EXPECT_TRUE(kept.profile == Input::GamepadProfile::Auto);
    EXPECT_NEAR(kept.deadzone, 0.95, 0.0001);
    EXPECT_NEAR(kept.sensitivity, 0.25, 0.0001);
    EXPECT_NEAR(kept.repeatDelay, 0.32, 0.0001); // lo que no es un número vuelve al valor por defecto
    EXPECT_NEAR(kept.repeatInterval, 0.06, 0.0001);
    EXPECT_TRUE(input.GamepadPreferencesRevision() == 1);
    input.SetGamepadPreferences(wild); // lo mismo, ya ajustado
    EXPECT_TRUE(input.GamepadPreferencesRevision() == 1);
  }

  // 22. Perfil: Auto elige por el fabricante, como siempre; el que fija el jugador vale para cualquier mando.
  {
    constexpr unsigned int MICROSOFT = 0x045E, SONY = 0x054C;
    const auto south = static_cast<std::size_t>(GamepadButton::South), l2 = static_cast<std::size_t>(GamepadButton::L2);
    EXPECT_TRUE(Input::HardwareMapping(Input::GamepadProfile::Auto, MICROSOFT)[south] == 0);
    EXPECT_TRUE(Input::HardwareMapping(Input::GamepadProfile::Auto, MICROSOFT)[l2] == -1); // sus gatillos son un eje
    EXPECT_TRUE(Input::HardwareMapping(Input::GamepadProfile::Auto, SONY)[south] == 1);
    EXPECT_TRUE(Input::HardwareMapping(Input::GamepadProfile::Auto, 0)[l2] == 6);
    EXPECT_TRUE(Input::HardwareMapping(Input::GamepadProfile::Xbox, SONY)[south] == 0);
    EXPECT_TRUE(Input::HardwareMapping(Input::GamepadProfile::PlayStation, MICROSOFT)[south] == 1);
    for (int button = 0; button < 12; ++button) {
      EXPECT_TRUE(Input::HardwareMapping(Input::GamepadProfile::Generic, MICROSOFT)[static_cast<std::size_t>(button)] == button);
    }

    FakeDevice device;
    InputManager input(device);
    input.Bind(Jump, Input::Gamepad{GamepadButton::South});
    Frame(input);
    Input::GamepadPreferences xbox;
    xbox.profile = Input::GamepadProfile::Xbox;
    input.SetGamepadPreferences(xbox);
    EXPECT_TRUE(Input::GetGamepadProfile() == Input::GamepadProfile::Xbox); // la GUI y los atajos del motor traducen igual
    EXPECT_TRUE(Input::LogicalToHardware(GamepadButton::South, 0) == 0);
    EXPECT_TRUE(Input::HardwareToLogical(0, 0) == GamepadButton::South);
    Frame(input);

    device.buttons.insert({0, 1}); // el botón 1 ya no es South
    Frame(input, {PressPad(0, 1)});
    EXPECT_FALSE(input.JustPressed(Jump) || input.Pressed(Jump));
    device.buttons = {{0, 0}};
    Frame(input, {ReleasePad(0, 1), PressPad(0, 0)});
    EXPECT_TRUE(input.JustPressed(Jump) && input.Pressed(Jump));

    // Cambiar de perfil con un botón pulsado no inventa una pulsación.
    device.buttons = {{0, 1}};
    input.SetGamepadPreferences({});
    Frame(input);
    EXPECT_TRUE(input.Pressed(Jump) && !input.JustPressed(Jump));
    EXPECT_TRUE(Input::GetGamepadProfile() == Input::GamepadProfile::Auto && Input::LogicalToHardware(GamepadButton::South, 0) == 1);
  }

  // 23. Gatillos: donde el perfil no tiene botón para L2 y R2, se leen de su eje; donde lo tiene, del botón.
  {
    FakeDevice device;
    InputManager input(device);
    enum { ZoomOut = 20, ZoomIn };
    input.Bind(ZoomOut, Input::Gamepad{GamepadButton::L2});
    input.Bind(ZoomIn, Input::Gamepad{GamepadButton::R2});
    Input::GamepadPreferences xbox;
    xbox.profile = Input::GamepadProfile::Xbox;
    input.SetGamepadPreferences(xbox);
    Frame(input);

    device.axes[{0, sf::Joystick::Axis::Z}] = 90.f; // juntos en Z: el izquierdo empuja hacia el lado positivo
    Frame(input);
    EXPECT_TRUE(input.JustPressed(ZoomOut) && !input.Pressed(ZoomIn));
    device.axes[{0, sf::Joystick::Axis::Z}] = -90.f; // y el derecho, hacia el negativo
    Frame(input);
    EXPECT_TRUE(input.JustReleased(ZoomOut) && input.JustPressed(ZoomIn));
    device.axes[{0, sf::Joystick::Axis::Z}] = 30.f; // a menos de medio recorrido no cuenta
    Frame(input);
    EXPECT_FALSE(input.Pressed(ZoomOut) || input.Pressed(ZoomIn));

    xbox.separateTriggers = true; // cada gatillo en su eje
    input.SetGamepadPreferences(xbox);
    device.axes[{0, sf::Joystick::Axis::Z}] = -90.f;
    Frame(input);
    EXPECT_FALSE(input.Pressed(ZoomOut) || input.Pressed(ZoomIn)); // Z negativo ya no es el derecho
    device.axes[{0, sf::Joystick::Axis::Z}] = 90.f;
    device.axes[{0, sf::Joystick::Axis::R}] = 90.f;
    Frame(input);
    EXPECT_TRUE(input.Pressed(ZoomOut) && input.Pressed(ZoomIn));

    Input::GamepadPreferences sony;
    sony.profile = Input::GamepadProfile::PlayStation; // aquí L2 y R2 son los botones 6 y 7
    input.SetGamepadPreferences(sony);
    Frame(input);
    EXPECT_FALSE(input.Pressed(ZoomOut) || input.Pressed(ZoomIn)); // los ejes ya no cuentan
    device.buttons.insert({0, 7});
    Frame(input, {PressPad(0, 7)});
    EXPECT_TRUE(input.JustPressed(ZoomIn) && !input.Pressed(ZoomOut));
    input.SetGamepadPreferences({});
  }

  // 23b. Gatillos que el sistema da por separado, como XInput con un mando de Xbox: se pulsan los dos a la vez, aunque en Z se anulen, y mandan sobre los ejes.
  {
    FakeDevice device;
    InputManager input(device);
    enum { Aim = 30, Fire };
    input.Bind(Aim, Input::Gamepad{GamepadButton::L2});
    input.Bind(Fire, Input::Gamepad{GamepadButton::R2});
    Input::GamepadPreferences xbox;
    xbox.profile = Input::GamepadProfile::Xbox;
    input.SetGamepadPreferences(xbox);
    Frame(input);

    device.axes[{0, sf::Joystick::Axis::Z}] = 0.f; // juntos en Z se anulan
    device.triggers[{0, true}] = 90.f;
    device.triggers[{0, false}] = 90.f;
    Frame(input);
    EXPECT_TRUE(input.JustPressed(Aim) && input.JustPressed(Fire));
    device.triggers[{0, false}] = 20.f; // a menos de medio recorrido no cuenta
    Frame(input);
    EXPECT_TRUE(input.Pressed(Aim) && input.JustReleased(Fire));
    device.triggers[{0, true}] = 10.f;
    device.axes[{0, sf::Joystick::Axis::Z}] = 90.f; // el eje ya no manda
    Frame(input);
    EXPECT_FALSE(input.Pressed(Aim) || input.Pressed(Fire));
    input.SetGamepadPreferences({});
  }

  // 24. Con qué se dio la última orden: lo usa una escena para enseñar las ayudas del teclado o las del mando.
  {
    FakeDevice device;
    InputManager input(device);
    EXPECT_TRUE(input.LastDevice() == Input::Device::KeyboardMouse);
    Frame(input, {PressPad(2, 0)});
    EXPECT_TRUE(input.LastDevice() == Input::Device::Gamepad);
    Frame(input, {sf::Event::MouseMoved{.position = {10, 10}}}); // también llega cuando la palanca mueve el cursor: no cuenta
    EXPECT_TRUE(input.LastDevice() == Input::Device::Gamepad);
    Frame(input, {sf::Event::MouseMovedRaw{.delta = {3, 0}}}); // el ratón de verdad sí
    EXPECT_TRUE(input.LastDevice() == Input::Device::KeyboardMouse);
    Frame(input, {MovePad(2, sf::Joystick::Axis::X, 4.f)}); // el temblor de una palanca en reposo no es una orden
    EXPECT_TRUE(input.LastDevice() == Input::Device::KeyboardMouse);
    Frame(input, {MovePad(2, sf::Joystick::Axis::X, -60.f)});
    EXPECT_TRUE(input.LastDevice() == Input::Device::Gamepad);
    Frame(input, {PressKey(Key::Space)});
    EXPECT_TRUE(input.LastDevice() == Input::Device::KeyboardMouse);
    Frame(input, {MovePad(1, sf::Joystick::Axis::PovY, 100.f)});
    EXPECT_TRUE(input.LastDevice() == Input::Device::Gamepad);
    Frame(input, {Scroll(sf::Mouse::Wheel::Vertical, 1.f)});
    EXPECT_TRUE(input.LastDevice() == Input::Device::KeyboardMouse);
    Frame(input, {PressMouse(sf::Mouse::Button::Left)});
    EXPECT_TRUE(input.LastDevice() == Input::Device::KeyboardMouse);
  }

  // 25. El mando en uso: el que dio la última orden si sigue conectado; si no, otro conectado; sin ninguno, nada.
  {
    FakeDevice device;
    InputManager input(device);
    EXPECT_FALSE(input.ActiveGamepad().has_value());
    device.connected = {1, 3};
    EXPECT_TRUE(input.ActiveGamepad() == 1u); // nadie pulsó nada: el primero conectado
    Frame(input, {PressPad(3, 0)});
    EXPECT_TRUE(input.ActiveGamepad() == 3u);
    device.connected = {1};
    EXPECT_TRUE(input.ActiveGamepad() == 1u); // el 3 se desconectó
    device.connected.clear();
    EXPECT_FALSE(input.ActiveGamepad().has_value());
  }

  // 26. Dirección de menú: un pulso al inclinar la palanca, otro tras la espera inicial y después uno por intervalo.
  {
    FakeDevice device;
    InputManager input(device);
    const auto none = sf::Vector2i{};
    Frame(input);
    EXPECT_TRUE(input.NavigationPulse() == none);

    device.axes[{0, sf::Joystick::Axis::X}] = 80.f;
    Frame(input, {}, 0.016f);
    EXPECT_TRUE(input.NavigationPulse() == sf::Vector2i(1, 0)); // al inclinar
    Frame(input, {}, 0.1f);
    Frame(input, {}, 0.1f);
    Frame(input, {}, 0.1f);
    EXPECT_TRUE(input.NavigationPulse() == none); // 0,3 s mantenida: todavía no repite
    Frame(input, {}, 0.03f);
    EXPECT_TRUE(input.NavigationPulse() == sf::Vector2i(1, 0)); // pasada la espera de 0,32 s
    Frame(input, {}, 0.1f);
    EXPECT_TRUE(input.NavigationPulse() == none);
    Frame(input, {}, 0.03f);
    EXPECT_TRUE(input.NavigationPulse() == sf::Vector2i(1, 0)); // y cada 0,12 s
    Frame(input, {}, 0.016f);
    EXPECT_TRUE(input.NavigationPulse() == none); // un pulso dura un frame

    device.axes[{0, sf::Joystick::Axis::X}] = 5.f; // dentro de la zona muerta es reposo
    Frame(input, {}, 0.5f);
    EXPECT_TRUE(input.NavigationPulse() == none);
    device.axes[{0, sf::Joystick::Axis::X}] = -80.f; // inclinar otra vez es otro pulso inmediato
    Frame(input, {}, 0.016f);
    EXPECT_TRUE(input.NavigationPulse() == sf::Vector2i(-1, 0));
    device.axes[{0, sf::Joystick::Axis::Y}] = 80.f; // cambiar de dirección sin soltar también
    Frame(input, {}, 0.016f);
    EXPECT_TRUE(input.NavigationPulse() == sf::Vector2i(-1, 1));
    device.axes.clear();
    Frame(input);

    // La cruceta manda sobre la palanca; hacia arriba SFML la da positiva y en pantalla arriba es negativo.
    device.axes[{0, sf::Joystick::Axis::PovY}] = 100.f;
    device.axes[{0, sf::Joystick::Axis::Y}] = 80.f;
    Frame(input, {}, 0.016f);
    EXPECT_TRUE(input.NavigationPulse() == sf::Vector2i(0, -1));
    device.axes.clear();
    Frame(input);

    // Invertir un eje le da la vuelta; más sensibilidad acorta el intervalo, no la espera inicial.
    Input::GamepadPreferences preferences;
    preferences.invertY = true;
    preferences.sensitivity = 2.f;
    preferences.deadzone = 0.5f;
    input.SetGamepadPreferences(preferences);
    device.axes[{0, sf::Joystick::Axis::Y}] = 40.f; // con esta zona muerta, 40 es reposo
    Frame(input, {}, 0.016f);
    EXPECT_TRUE(input.NavigationPulse() == none);
    device.axes[{0, sf::Joystick::Axis::Y}] = 80.f;
    Frame(input, {}, 0.016f);
    EXPECT_TRUE(input.NavigationPulse() == sf::Vector2i(0, -1));
    Frame(input, {}, 0.3f);
    EXPECT_TRUE(input.NavigationPulse() == none);
    Frame(input, {}, 0.03f);
    EXPECT_TRUE(input.NavigationPulse() == sf::Vector2i(0, -1));
    Frame(input, {}, 0.07f); // el intervalo de 0,12 s pasa a 0,06 s
    EXPECT_TRUE(input.NavigationPulse() == sf::Vector2i(0, -1));

    // Cambiar un ajuste con la palanca inclinada no da un pulso; en pausa, la dirección es neutra.
    preferences.sensitivity = 1.f;
    input.SetGamepadPreferences(preferences);
    Frame(input, {}, 0.016f);
    EXPECT_TRUE(input.NavigationPulse() == none);
    device.axes.clear();
    Frame(input);
    device.axes[{0, sf::Joystick::Axis::X}] = 90.f;
    Frame(input, {}, 0.016f);
    EXPECT_TRUE(input.NavigationPulse() == sf::Vector2i(1, 0));
    input.SetPaused(true);
    EXPECT_TRUE(input.NavigationPulse() == none);
    input.SetPaused(false);
    input.SetGamepadPreferences({});
  }

  // 27. La palanca que mueve el cursor: en reposo dentro de la zona muerta; fuera, lo que marca por la sensibilidad.
  {
    FakeDevice device;
    InputManager input(device);
    EXPECT_TRUE(input.PointerDirection() == sf::Vector2f{});
    device.axes[{0, sf::Joystick::Axis::X}] = 8.f; // 0,08 con la zona muerta de 0,1
    EXPECT_TRUE(input.PointerDirection() == sf::Vector2f{});
    device.axes[{0, sf::Joystick::Axis::X}] = 50.f;
    device.axes[{0, sf::Joystick::Axis::Y}] = -100.f;
    EXPECT_TRUE((input.PointerDirection() - sf::Vector2f(0.5f, -1.f)).length() < 0.0001f); // sin retocar: como siempre

    Input::GamepadPreferences preferences;
    preferences.sensitivity = 2.f;
    preferences.invertX = true;
    preferences.invertY = true;
    input.SetGamepadPreferences(preferences);
    EXPECT_TRUE((input.PointerDirection() - sf::Vector2f(-1.f, 2.f)).length() < 0.0001f);
    preferences.deadzone = 0.95f; // casi todo el recorrido es reposo, pero el fondo sigue contando
    input.SetGamepadPreferences(preferences);
    EXPECT_TRUE(input.PointerDirection() != sf::Vector2f{});
    device.axes[{0, sf::Joystick::Axis::Y}] = 0.f;
    EXPECT_TRUE(input.PointerDirection() == sf::Vector2f{});

    // Sigue al mando que dio la última orden, y no depende de la pausa: el cursor se mueve con la pausa abierta.
    input.SetGamepadPreferences({});
    device.axes.clear();
    device.axes[{1, sf::Joystick::Axis::X}] = -70.f;
    EXPECT_TRUE(input.PointerDirection() == sf::Vector2f{}); // el mando 1 todavía no dio ninguna orden
    Frame(input, {MovePad(1, sf::Joystick::Axis::X, -70.f)});
    EXPECT_TRUE((input.PointerDirection() - sf::Vector2f(-0.7f, 0.f)).length() < 0.0001f);
    input.SetPaused(true);
    EXPECT_TRUE((input.PointerDirection() - sf::Vector2f(-0.7f, 0.f)).length() < 0.0001f);
  }

  // 28. Formato de Save.json: ida y vuelta; lo que falta se queda como estaba; un campo mal escrito invalida el valor.
  {
    Input::GamepadPreferences preferences;
    preferences.profile = Input::GamepadProfile::PlayStation;
    preferences.deadzone = 0.25f;
    preferences.sensitivity = 1.5f;
    preferences.invertY = true;
    preferences.repeatDelay = 0.4f;
    preferences.repeatInterval = 0.2f;
    preferences.separateTriggers = true;
    const nlohmann::json json = ToJson(preferences);
    EXPECT_TRUE(json["profile"] == "playstation" && json["invertY"] == true && json["invertX"] == false && json["separateTriggers"] == true);
    EXPECT_TRUE(GamepadPreferencesFromJson(json) == preferences);
    EXPECT_TRUE(GamepadPreferencesFromJson(ToJson(Input::GamepadPreferences{})) == Input::GamepadPreferences{});

    Input::GamepadPreferences base; // lo que el motor trae de Config.json
    base.deadzone = 0.2f;
    const auto partial = GamepadPreferencesFromJson(nlohmann::json::parse(R"({"profile": "xbox", "invertX": true})"), base);
    EXPECT_TRUE(partial && partial->profile == Input::GamepadProfile::Xbox && partial->invertX);
    EXPECT_NEAR(partial ? partial->deadzone : 0.f, 0.2, 0.0001);
    const auto bounded = GamepadPreferencesFromJson(nlohmann::json::parse(R"({"deadzone": 5, "sensitivity": 100})"));
    EXPECT_NEAR(bounded ? bounded->deadzone : 0.f, 0.95, 0.0001); // lo guardado también se ajusta
    EXPECT_NEAR(bounded ? bounded->sensitivity : 0.f, 3.0, 0.0001);
    EXPECT_TRUE(GamepadPreferencesFromJson(nlohmann::json::object()) == Input::GamepadPreferences{});

    for (const char *text : {"null", "[]", "\"xbox\"", R"({"profile": "nintendo"})", R"({"profile": 1})", R"({"deadzone": "low"})",
                             R"({"invertX": 1})", R"({"separateTriggers": "yes"})"}) {
      EXPECT_FALSE(GamepadPreferencesFromJson(nlohmann::json::parse(text)).has_value());
    }
  }

  return TestSupport::Result();
}
