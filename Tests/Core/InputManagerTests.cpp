#include "Managers/InputManager.h"
#include "TestSupport.h"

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

    bool KeyDown(Key key) const override { return keys.contains(key); }
    bool MouseDown(sf::Mouse::Button button) const override { return mouse.contains(button); }
    bool JoystickDown(unsigned int id, unsigned int button) const override { return buttons.contains({id, button}); }
    float JoystickAxis(unsigned int id, sf::Joystick::Axis axis) const override {
      const auto found = axes.find({id, axis});
      return found != axes.end() ? found->second : 0.f; // un eje sin valor está en reposo
    }
  };

  // Reproduce un frame del motor: empezar, repartir los eventos y calcular los flancos.
  void Frame(InputManager &input, std::initializer_list<sf::Event> events = {}) {
    input.BeginFrame();
    for (const sf::Event &event : events) {
      input.ProcessEvent(event);
    }
    input.Update();
  }

  sf::Event PressKey(Key key) { return sf::Event::KeyPressed{.scancode = key}; }
  sf::Event ReleaseKey(Key key) { return sf::Event::KeyReleased{.scancode = key}; }
  sf::Event PressMouse(sf::Mouse::Button button) { return sf::Event::MouseButtonPressed{.button = button, .position = {}}; }
  sf::Event ReleaseMouse(sf::Mouse::Button button) { return sf::Event::MouseButtonReleased{.button = button, .position = {}}; }
  sf::Event PressPad(unsigned int id, unsigned int button) { return sf::Event::JoystickButtonPressed{.joystickId = id, .button = button}; }
  sf::Event ReleasePad(unsigned int id, unsigned int button) { return sf::Event::JoystickButtonReleased{.joystickId = id, .button = button}; }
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

  // 20. Consultas de las herramientas (4C.8): cada control enlazado, ordenado por acción, y el estado en neutro.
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

  return TestSupport::Result();
}
