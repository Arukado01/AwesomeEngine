// Destino de los eventos con un juego alojado (4C.7, Docs 12 §10): foco, teclado, ratón, mando y repeticiones, sin ventana.
#include "Editor/GameInput.h"
#include "TestSupport.h"

#include <cstdlib>

namespace {
  using AeEditor::GameInput;
  using AeEditor::GameRoute;

  sf::Event Key(sf::Keyboard::Scan scancode, bool shift = false) {
    return sf::Event::KeyPressed{.code = sf::Keyboard::Key::Unknown, .scancode = scancode, .shift = shift};
  }
  sf::Event KeyUp(sf::Keyboard::Scan scancode) { return sf::Event::KeyReleased{.code = sf::Keyboard::Key::Unknown, .scancode = scancode}; }
  sf::Event Text(char32_t unicode) { return sf::Event::TextEntered{unicode}; }
  sf::Event Press() { return sf::Event::MouseButtonPressed{sf::Mouse::Button::Left, {10, 10}}; }
  sf::Event Release() { return sf::Event::MouseButtonReleased{sf::Mouse::Button::Left, {10, 10}}; }
  sf::Event Move() { return sf::Event::MouseMoved{{10, 10}}; }
  sf::Event Pad() { return sf::Event::JoystickButtonPressed{0, 1}; }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }

  // 1. Sin foco de juego nada llega al juego: ni teclas (los atajos del motor no se disparan), ni ratón, ni mando.
  {
    GameInput input;
    EXPECT_FALSE(input.Focused());
    EXPECT_TRUE(input.Route(Key(sf::Keyboard::Scan::Escape), false, true) == GameRoute::Editor);
    EXPECT_TRUE(input.Route(Text(U'a'), false, true) == GameRoute::Editor);
    EXPECT_TRUE(input.Route(Move(), true, true) == GameRoute::Editor);
    EXPECT_TRUE(input.Route(sf::Event::MouseWheelScrolled{sf::Mouse::Wheel::Vertical, 1.f, {5, 5}}, true, true) == GameRoute::Editor);
    EXPECT_TRUE(input.Route(sf::Event::MouseMovedRaw{{3, 4}}, true, true) == GameRoute::Editor);
    EXPECT_TRUE(input.Route(Pad(), false, true) == GameRoute::Dropped);
  }

  // 2. Un clic en la vista da el foco de juego y llega también al juego; un clic fuera no lo da.
  {
    GameInput input;
    EXPECT_TRUE(input.Route(Press(), false, true) == GameRoute::Editor);
    EXPECT_FALSE(input.Focused());
    EXPECT_TRUE(input.Route(Press(), true, true) == GameRoute::Both);
    EXPECT_TRUE(input.Focused());
  }

  // 3. Con foco: el teclado va solo al juego, sin repeticiones ni el carácter que traen.
  {
    GameInput input;
    input.SetFocus(true);
    EXPECT_TRUE(input.Route(Key(sf::Keyboard::Scan::A), false, true) == GameRoute::Game);
    EXPECT_TRUE(input.Route(Text(U'a'), false, true) == GameRoute::Game);
    EXPECT_TRUE(input.Route(Key(sf::Keyboard::Scan::A), false, true) == GameRoute::Dropped);
    EXPECT_TRUE(input.Route(Text(U'a'), false, true) == GameRoute::Dropped);
    EXPECT_TRUE(input.Route(KeyUp(sf::Keyboard::Scan::A), false, true) == GameRoute::Game);
    EXPECT_TRUE(input.Route(Key(sf::Keyboard::Scan::A), false, true) == GameRoute::Game);
  }

  // 4. Con foco: el ratón sobre la vista va a los dos; fuera, al editor; la suelta llega aunque el puntero haya salido.
  {
    GameInput input;
    input.SetFocus(true);
    EXPECT_TRUE(input.Route(Move(), true, true) == GameRoute::Both);
    EXPECT_TRUE(input.Route(Move(), false, true) == GameRoute::Editor);
    EXPECT_TRUE(input.Route(sf::Event::MouseWheelScrolled{sf::Mouse::Wheel::Vertical, 1.f, {5, 5}}, true, true) == GameRoute::Both);
    EXPECT_TRUE(input.Route(Release(), false, true) == GameRoute::Both);
    EXPECT_TRUE(input.Route(sf::Event::MouseMovedRaw{{3, 4}}, false, true) == GameRoute::Game);
    EXPECT_TRUE(input.Focused());
  }

  // 5. El mando solo vale de la ventana principal: cada ventana de SFML lo sondea y repetiría sus eventos (H-27).
  {
    GameInput input;
    input.SetFocus(true);
    EXPECT_TRUE(input.Route(Pad(), false, true) == GameRoute::Game);
    EXPECT_TRUE(input.Route(Pad(), false, false) == GameRoute::Dropped);
    EXPECT_TRUE(input.Route(sf::Event::JoystickMoved{0, sf::Joystick::Axis::X, 50.f}, false, true) == GameRoute::Game);
  }

  // 6. Cerrar, cambiar de tamaño o de foco son eventos de la ventana: del editor, también con foco de juego (H-26).
  {
    GameInput input;
    input.SetFocus(true);
    EXPECT_TRUE(input.Route(sf::Event::Closed{}, false, true) == GameRoute::Editor);
    EXPECT_TRUE(input.Route(sf::Event::Resized{{800, 600}}, false, true) == GameRoute::Editor);
    EXPECT_TRUE(input.Route(sf::Event::FocusLost{}, false, true) == GameRoute::Editor);
    EXPECT_TRUE(input.Route(sf::Event::FocusGained{}, false, true) == GameRoute::Editor);
    EXPECT_TRUE(input.Route(sf::Event::MouseLeft{}, false, true) == GameRoute::Editor);
    EXPECT_TRUE(input.Focused());
  }

  // 7. Mayús+F1 devuelve el foco al editor sin llegar al juego; F1 solo sí llega.
  {
    GameInput input;
    input.SetFocus(true);
    EXPECT_TRUE(input.Route(Key(sf::Keyboard::Scan::F1), false, true) == GameRoute::Game);
    EXPECT_TRUE(input.Route(KeyUp(sf::Keyboard::Scan::F1), false, true) == GameRoute::Game);
    EXPECT_TRUE(input.Route(Key(sf::Keyboard::Scan::F1, true), false, true) == GameRoute::Editor);
    EXPECT_FALSE(input.Focused());
    EXPECT_TRUE(input.Route(Key(sf::Keyboard::Scan::Escape), false, true) == GameRoute::Editor);
  }

  // 8. Un clic fuera de la vista quita el foco; lo que siguiera pulsado se olvida y la siguiente pulsación es nueva.
  {
    GameInput input;
    input.SetFocus(true);
    EXPECT_TRUE(input.Route(Key(sf::Keyboard::Scan::Space), false, true) == GameRoute::Game);
    EXPECT_TRUE(input.Route(Press(), false, true) == GameRoute::Editor);
    EXPECT_FALSE(input.Focused());
    EXPECT_TRUE(input.Route(Press(), true, true) == GameRoute::Both);
    EXPECT_TRUE(input.Route(Key(sf::Keyboard::Scan::Space), false, true) == GameRoute::Game); // sin su suelta, no es repetición
  }

  return TestSupport::Result();
}
