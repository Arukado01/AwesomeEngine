#include "Probe.h"

using namespace Probe;

// El constructor solo prepara formas y textos; el estado de partida se instala en Start.
Game::Game(EngineContext &context) : Scene(context) {
  InitBoard();
  InitHint();
}

// Tablero centrado con un margen fijo: la muestra estática de la plantilla.
void Game::InitBoard() {
  board.setPosition({BOARD_MARGIN, BOARD_MARGIN});
  board.setSize(gConfig.windowSize - sf::Vector2f(BOARD_MARGIN, BOARD_MARGIN) * 2.f);
  board.setFillColor(BOARD_COLOR);
  board.setOutlineColor(BOARD_BORDER_COLOR);
  board.setOutlineThickness(BOARD_OUTLINE_THICKNESS);

  marker.shape.setSize(MARKER_SIZE);
  marker.shape.setOrigin(marker.shape.getGeometricCenter()); // la posición pasa a ser el centro del marcador
}

// Ayuda centrada en el margen inferior.
void Game::InitHint() {
  hint.setString(HINT_TEXT);
  hint.setCharacterSize(HINT_TEXT_SIZE);
  hint.setFillColor(HINT_COLOR);
  hint.setOrigin(hint.getLocalBounds().getCenter());
  hint.setPosition({gConfig.windowSize.x / 2.f, gConfig.windowSize.y - BOARD_MARGIN / 2.f});
}

// Cada Start (al entrar o al pulsar R) devuelve el marcador al centro con el primer color.
void Game::Start() {
  ctx.cursor.SetVisible(false); // la escena no usa el ratón; la pausa lo vuelve a mostrar
  BindInputs();

  marker.color = 0;
  marker.shape.setFillColor(MARKER_COLORS[marker.color]);
  marker.shape.setPosition(gConfig.windowSize / 2.f);
}

// El motor borra los bindings al cambiar de escena: se enlazan de nuevo en cada Start.
void Game::BindInputs() {
  ctx.input.Bind(MoveLeft, Input::Keyboard{sf::Keyboard::Scan::Left});
  ctx.input.Bind(MoveLeft, Input::Keyboard{sf::Keyboard::Scan::A});
  ctx.input.Bind(MoveLeft, Input::Axis{sf::Joystick::Axis::X, -STICK_THRESHOLD});

  ctx.input.Bind(MoveRight, Input::Keyboard{sf::Keyboard::Scan::Right});
  ctx.input.Bind(MoveRight, Input::Keyboard{sf::Keyboard::Scan::D});
  ctx.input.Bind(MoveRight, Input::Axis{sf::Joystick::Axis::X, STICK_THRESHOLD});

  ctx.input.Bind(MoveUp, Input::Keyboard{sf::Keyboard::Scan::Up});
  ctx.input.Bind(MoveUp, Input::Keyboard{sf::Keyboard::Scan::W});
  ctx.input.Bind(MoveUp, Input::Axis{sf::Joystick::Axis::Y, -STICK_THRESHOLD});

  ctx.input.Bind(MoveDown, Input::Keyboard{sf::Keyboard::Scan::Down});
  ctx.input.Bind(MoveDown, Input::Keyboard{sf::Keyboard::Scan::S});
  ctx.input.Bind(MoveDown, Input::Axis{sf::Joystick::Axis::Y, STICK_THRESHOLD});

  ctx.input.Bind(ChangeColor, Input::Keyboard{sf::Keyboard::Scan::Space});
  ctx.input.Bind(ChangeColor, Input::Gamepad{GamepadButton::South});
}

void Game::Update() {
  ++counters.updates;
  if (ctx.cursor.IsCaptured() != control.capture) {
    ctx.cursor.SetCaptured(control.capture); // la prueba de la vista de juego pide encerrar o soltar el ratón
  }
  UpdateMarker();
}

// Lo que llega a la escena, para la prueba de la vista de juego del editor.
void Game::OnEvent(const sf::Event &event) {
  if (event.is<sf::Event::KeyPressed>()) {
    ++counters.keys;
  } else if (const auto *pressed = event.getIf<sf::Event::MouseButtonPressed>()) {
    ++counters.clicks;
    counters.lastClick = pressed->position;
  }
}

// Mueve el marcador según las acciones, lo mantiene dentro del tablero y alterna su color.
void Game::UpdateMarker() {
  sf::Vector2f direction;
  if (ctx.input.Pressed(MoveLeft)) {
    direction.x -= 1.f;
  }
  if (ctx.input.Pressed(MoveRight)) {
    direction.x += 1.f;
  }
  if (ctx.input.Pressed(MoveUp)) {
    direction.y -= 1.f;
  }
  if (ctx.input.Pressed(MoveDown)) {
    direction.y += 1.f;
  }
  if (direction != sf::Vector2f()) {
    marker.shape.move(direction.normalized() * MARKER_SPEED * ctx.time.GetDeltaTime()); // misma velocidad en diagonal
  }

  const sf::Vector2f low = board.getPosition() + MARKER_SIZE / 2.f;
  const sf::Vector2f high = board.getPosition() + board.getSize() - MARKER_SIZE / 2.f;
  const sf::Vector2f position = marker.shape.getPosition();
  marker.shape.setPosition({std::clamp(position.x, low.x, high.x), std::clamp(position.y, low.y, high.y)});

  if (ctx.input.JustPressed(ChangeColor)) {
    marker.color = (marker.color + 1) % MARKER_COLORS.size();
    marker.shape.setFillColor(MARKER_COLORS[marker.color]);
  }
}

// Tablero, marcador y ayuda, en ese orden.
void Game::Render() const {
  ctx.renderer.Draw(board);
  ctx.renderer.Draw(marker.shape);
  ctx.renderer.Draw(hint);
}
