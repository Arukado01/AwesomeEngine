// Destino de los eventos con un juego alojado.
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

  // Sin foco de juego no le llega nada.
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

  // Un clic en la vista da el foco de juego.
  {
    GameInput input;
    EXPECT_TRUE(input.Route(Press(), false, true) == GameRoute::Editor);
    EXPECT_FALSE(input.Focused());
    EXPECT_TRUE(input.Route(Press(), true, true) == GameRoute::Both);
    EXPECT_TRUE(input.Focused());
  }

  // Con foco el teclado va solo al juego.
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

  // Con foco el ratón va a ambos sobre la vista.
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

  // El mando solo vale desde la ventana principal.
  {
    GameInput input;
    input.SetFocus(true);
    EXPECT_TRUE(input.Route(Pad(), false, true) == GameRoute::Game);
    EXPECT_TRUE(input.Route(Pad(), false, false) == GameRoute::Dropped);
    EXPECT_TRUE(input.Route(sf::Event::JoystickMoved{0, sf::Joystick::Axis::X, 50.f}, false, true) == GameRoute::Game);
  }

  // Los eventos de ventana son del editor.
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

  // Mayús+F1 devuelve el foco sin llegar al juego.
  {
    GameInput input;
    input.SetFocus(true);
    EXPECT_TRUE(input.Route(Key(sf::Keyboard::Scan::F1), false, true) == GameRoute::Game);
    EXPECT_TRUE(input.Route(KeyUp(sf::Keyboard::Scan::F1), false, true) == GameRoute::Game);
    EXPECT_TRUE(input.Route(Key(sf::Keyboard::Scan::F1, true), false, true) == GameRoute::Editor);
    EXPECT_FALSE(input.Focused());
    EXPECT_TRUE(input.Route(Key(sf::Keyboard::Scan::Escape), false, true) == GameRoute::Editor);
  }

  // Un clic fuera quita el foco y olvida lo pulsado.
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
