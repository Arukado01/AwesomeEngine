#include "Isla.h"

#include <algorithm>

using namespace Isla;

namespace {
  constexpr const char *SPAWN_MARKER = "aparicion"; // este marcador pide el prefab de su nombre
  constexpr const char *EXIT_NAME = "Salida"; // el objeto que el juego busca por su nombre
} // namespace

// El constructor registra comportamientos y ayuda, el nivel va en Start.
Game::Game(EngineContext &context) : DocumentScene(context, "Isla", FIRST_LEVEL) {
  RegisterBehavior<PlayerController>("PlayerController",
                                     {{"speed", DocumentWorld::ParameterType::Number, PLAYER_SPEED, 0, PLAYER_MAX_SPEED}});

  hint.setString(HINT_TEXT);
  hint.setCharacterSize(HINT_TEXT_SIZE);
  hint.setFillColor(HINT_COLOR);
  hint.setOrigin(hint.getLocalBounds().getCenter());
  hint.setPosition({gConfig.windowSize.x / 2.f, gConfig.windowSize.y - HINT_MARGIN});
}

// Cada Start enlaza las acciones y relee el nivel.
void Game::Start() {
  // Sin posproceso, el primer frame se compara con la vista de edición.
  RenderPolicy policy;
  policy.effects = false;
  ctx.renderer.SetPolicy(policy);
  ctx.cursor.SetVisible(false); // la escena no usa el ratón y la pausa lo muestra
  BindInputs();
  DocumentScene::Start();
}

// Start repone los bindings que borra el cambio de escena.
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
}

// Al empezar crea los prefabs de cada «aparicion» y busca la salida.
void Game::OnLevelStart() {
  spawned = 0;
  entries = 0;
  exit.reset();
  for (const DocumentWorld::Instance *marker : World().FindByMarker(SPAWN_MARKER)) {
    spawned += SpawnPrefab(marker->object.name, marker->Position()) != 0 ? 1 : 0;
  }
  if (const DocumentWorld::Instance *found = World().FindByName(EXIT_NAME)) {
    exit = found->Position();
  }
}

// Reglas del nivel, aquí el sonido de la meta.
void Game::OnLevelUpdate() {
  for (const DocumentWorld::TriggerEvent &event : World().TriggerEvents()) {
    entries += event.entered ? 1 : 0;
    const DocumentWorld::Instance *trigger = World().Find(event.trigger);
    const auto *marker = trigger ? trigger->object.Find<SceneDocument::Marker>() : nullptr;
    if (event.entered && marker && marker->kind == "goal") {
      PlaySound(event.trigger); // false si la meta no tiene componente audio
    }
  }
}

// El nivel con su cámara y la ayuda encima.
void Game::Render() const {
  DocumentScene::Render();
  ctx.renderer.Draw(hint);
}

PlayerController::PlayerController(DocumentScene &scene, const DocumentWorld::Params &params)
    : scene(scene), speed(static_cast<float>(std::get<double>(params.at("speed")))) {}

void PlayerController::Start(DocumentWorld &, DocumentWorld::Instance &self) {
  if (const auto *sprite = self.object.Find<SceneDocument::Sprite>()) {
    color = sprite->color;
  }
}

// Mueve su objeto sin salir de la ventana, igual en diagonal.
void PlayerController::Update(DocumentWorld &, DocumentWorld::Instance &self, float deltaTime) {
  const InputManager &input = scene.Context().input;
  sf::Vector2f direction;
  if (input.Pressed(MoveLeft)) {
    direction.x -= 1.f;
  }
  if (input.Pressed(MoveRight)) {
    direction.x += 1.f;
  }
  if (input.Pressed(MoveUp)) {
    direction.y -= 1.f;
  }
  if (input.Pressed(MoveDown)) {
    direction.y += 1.f;
  }
  if (direction == sf::Vector2f()) {
    return;
  }
  const sf::Vector2f step = direction.normalized() * speed * deltaTime;
  SceneDocument::Vector &position = self.object.transform.position;
  position[0] = std::clamp(position[0] + step.x, 0.0, static_cast<double>(gConfig.windowSize.x));
  position[1] = std::clamp(position[1] + step.y, 0.0, static_cast<double>(gConfig.windowSize.y));
}

// Entrar en un disparador "goal" tiñe el sprite hasta salir.
void PlayerController::OnTriggerEnter(DocumentWorld &, DocumentWorld::Instance &self, DocumentWorld::Instance &other) {
  const auto *marker = other.object.Find<SceneDocument::Marker>();
  if (auto *sprite = self.object.Find<SceneDocument::Sprite>(); sprite && marker && marker->kind == "goal") {
    sprite->color = {GOAL_COLOR.r, GOAL_COLOR.g, GOAL_COLOR.b, GOAL_COLOR.a};
  }
}

void PlayerController::OnTriggerExit(DocumentWorld &, DocumentWorld::Instance &self, DocumentWorld::Instance &other) {
  const auto *marker = other.object.Find<SceneDocument::Marker>();
  if (auto *sprite = self.object.Find<SceneDocument::Sprite>(); sprite && marker && marker->kind == "goal") {
    sprite->color = color;
  }
}
