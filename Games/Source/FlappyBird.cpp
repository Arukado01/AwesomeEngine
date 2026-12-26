// Copyright (c) 2026 Carlos Cortina

#include "FlappyBird.h"

#include <numeric>

using namespace FlappyBird;

Game::Game(EngineContext &context) : Scene(context), audioGroup(context.audio.CreateGroup()) {
  gameOverCooldown.Bind(ctx.time); // Se congela junto con la pausa
  gameOverCooldown.SetDuration(GAME_OVER_DELAY);

  InitGeneration();
  InitBackground();
  InitAudio();
  InitMenu();
}

// Iniciar Aves y Stats
void Game::InitGeneration() {
  InitBirds();
  InitStats();
}

void Game::InitBackground() {
  for (std::size_t i = 0; i < backgroundLayers.size(); i++) {
    auto &layer = backgroundLayers[i];

    if (sf::Texture *texture = ctx.resources.FetchTexture(BACKGROUND_TEXTURE_FILENAMES[i])) {
      texture->setRepeated(true);
      texture->setSmooth(false);
      layer.shape.setTexture(texture);
    }

    layer.shape.setFillColor(BACKGROUND_TINT);
    layer.shape.setSize(gConfig.windowSize);
  }

  UpdateBackground(0);
}

// Carga la música de fondo y el sonido del salto
void Game::InitAudio() {
  if (auto track = ctx.resources.FetchMusic(MUSIC_FILENAME)) {
    music = audioGroup.AddMusic(std::move(*track), MUSIC_VOLUME, true); // true = en bucle
  }

  jumpSound = audioGroup.AddSound(ctx.resources.AcquireSound(JUMP_SOUND_FILENAME), JUMP_SOUND_VOLUME);
}

void Game::UpdateBackground(float deltaTime) {
  for (std::size_t i = 0; i < backgroundLayers.size(); i++) {
    auto &layer = backgroundLayers[i];
    const sf::Texture *texture = layer.shape.getTexture();
    if (!texture) {
      continue;
    }

    const sf::Vector2f textureSize(texture->getSize());
    const float scale = gConfig.windowSize.y / textureSize.y;

    layer.offset = std::fmod(layer.offset + OBSTACLE_SPEED * BACKGROUND_SPEED_FACTORS[i] * deltaTime / scale, textureSize.x);
    layer.shape.setTextureRect({{(int)layer.offset, 0}, sf::Vector2i(gConfig.windowSize / scale)});
  }
}

// Loop que recorre cada ave generada y llama init bird en cada caso
void Game::InitBirds() {
  for (auto &bird : generation.birds) {
    InitBird(bird);
  }
}

// Configura la forma de cada ave
void Game::InitBird(Bird &bird) {
  bird.shape.setTexture(ctx.resources.FetchTexture(BIRD_TEXTURE_FILENAME));
  bird.shape.setFillColor(ctx.random.Color(sf::Color::Black, sf::Color::White));
  bird.shape.setSize(gConfig.windowSize.componentWiseMul({0.05f, 0.05f}));
  bird.shape.setOrigin(bird.shape.getGeometricCenter());
  bird.shape.setPosition(gConfig.windowSize / 2.f);
}

void Game::InitStats() {
  generation.indexText.setFillColor(STATS_TEXT_COLOR);
  generation.indexText.setOutlineThickness(2);
  generation.indexText.setString("Generation: 0");
  generation.indexText.setPosition({10, 10});

  generation.birdCountText.setFillColor(STATS_TEXT_COLOR);
  generation.birdCountText.setOutlineThickness(2);
  generation.birdCountText.setString("Birds: " + std::to_string(BIRD_COUNT));
  sf::Vector2f offsetBirdCount(0, generation.indexText.getGlobalBounds().size.y * 2);
  generation.birdCountText.setPosition(generation.indexText.getPosition() + offsetBirdCount);

  generation.scoreText.setFillColor(STATS_TEXT_COLOR);
  generation.scoreText.setOutlineThickness(2);
  generation.scoreText.setString("Score: 0");
  sf::Vector2f offsetScore(0, generation.birdCountText.getGlobalBounds().size.y * 2);
  generation.scoreText.setPosition(generation.birdCountText.getPosition() + offsetScore);
}

void Game::Start() {
  screen = Screen::Menu;
  ctx.cursor.SetVisible(true);

  if (music) {
    audioGroup.Play(*music);
  }
}

// Arranca una partida en el modo elegido
void Game::StartMatch(Mode selected) {
  mode = selected;
  screen = Screen::Playing;
  ctx.cursor.SetVisible(false);

  obstacles.clear();

  StartGeneration();

  EventObstacleSpawn();

  clock.restart();
}

void Game::StartGeneration() {
  StartBirds();
  StartStats();
}

void Game::StartBirds() {
  for (auto &bird : generation.birds) {
    StartBird(bird);
  }

  // Un jugador, solo vuela la primera ave
  if (mode == Mode::Player) {
    for (std::size_t i = 1; i < generation.birds.size(); i++) {
      generation.birds[i].alive = false;
    }
  }
}

void Game::StartBird(Bird &bird) {
  EventRestartBird(bird);
  std::ranges::generate(bird.weights, [&] { return ctx.random.Float(-1, 1); });
}

void Game::StartStats() {
  generation.index = 0;
  generation.indexText.setString("Generation: 0");

  generation.birdCount = BIRD_COUNT;
  generation.birdCountText.setString("Birds: " + std::to_string(generation.birdCount));

  generation.score = 0;
  generation.scoreText.setString("Score: 0");

  generation.birdCount = (mode == Mode::Player) ? 1 : BIRD_COUNT;
}

void Game::Update() {

  if (screen == Screen::Menu) {
    UpdateMenu();
    return;
  }

  if (screen == Screen::GameOver) {
    return;
  }

  UpdateBackground(ctx.time.GetDeltaTime());

  UpdateGeneration();
  UpdateObstacles();

  if (ShouldObstacleSpawn()) {
    EventObstacleSpawn();
  }

  HandleCollisions();
}

// Se actualiza cada ave viva y detecta scored
void Game::UpdateGeneration() {
  bool scored = false;

  for (auto &bird : generation.birds) {
    if (!bird.alive) {
      continue;
    }

    int previousTargetObstacleIndex = bird.targetObstacleIndex;

    UpdateBird(bird);

    if (bird.targetObstacleIndex > previousTargetObstacleIndex) {
      scored = true;
    }
  }

  if (scored) {
    generation.score++;
    generation.scoreText.setString("Score: " + std::to_string(generation.score));
  }
}

void Game::UpdateBird(Bird &bird) {
  UpdateBirdTargetObstacle(bird);

  if (mode == Mode::AI && ShouldBirdJump(bird)) {
    EventBirdJump(bird);
  }

  UpdateBirdMove(bird);
  UpdateBirdRotation(bird);
}

void Game::UpdateBirdTargetObstacle(Bird &bird) {
  for (std::size_t i = 0; i < obstacles.size(); i++) {
    float birdLeftX = bird.shape.getPosition().x - bird.shape.getSize().x / 2;
    float obstacleRightX = obstacles[i].top.getPosition().x + obstacles[i].top.getSize().x / 2;

    if (birdLeftX < obstacleRightX) {
      bird.targetObstacleIndex = (int)i;
      break;
    }
  }
}

void Game::UpdateBirdMove(Bird &bird) {
  bird.velocity.y += BIRD_GRAVITY * ctx.time.GetDeltaTime();
  bird.shape.move(bird.velocity * ctx.time.GetDeltaTime());
}

void Game::UpdateBirdRotation(Bird &bird) {
  float velocityAdjusted = bird.velocity.y + BIRD_ROTATION_VELOCITY_OFFSET;
  float normalizedVelocity = std::clamp(velocityAdjusted / BIRD_ROTATION_VELOCITY_RANGE, 0.f, 1.f);
  float targetAngle = std::lerp(BIRD_ANGLE_MIN, BIRD_ANGLE_MAX, normalizedVelocity);

  bird.shape.setRotation(sf::degrees(targetAngle));
}

void Game::UpdateObstacles() {
  for (auto &obstacle : obstacles) {
    UpdateObstacle(obstacle);
  }
}

void Game::UpdateObstacle(Obstacle &obstacle) {
  obstacle.top.move({-OBSTACLE_SPEED * ctx.time.GetDeltaTime(), 0});
  obstacle.bottom.move({-OBSTACLE_SPEED * ctx.time.GetDeltaTime(), 0});
}

void Game::EventRestartBird(Bird &bird) {
  bird.shape.setPosition({bird.shape.getPosition().x, gConfig.windowSize.y / 2});

  bird.velocity = {};
  bird.targetObstacleIndex = 0;
  bird.alive = true;
  bird.timeAlive = 0;
}

// Crear nuevos obstaculos(pipe) al final del vector, se configura y se posiciona justo al lado derecho de la pantalla
void Game::EventObstacleSpawn() {
  auto &obstacle = obstacles.emplace_back();

  float gapSize = ctx.random.Float(OBSTACLE_GAP_MIN, OBSTACLE_GAP_MAX);
  float centerY = ctx.random.Float(gapSize / 2, gConfig.windowSize.y - gapSize / 2);
  float topHeight = centerY - gapSize / 2;
  float bottomHeight = gConfig.windowSize.y - (centerY + gapSize / 2);

  obstacle.top.setTexture(ctx.resources.FetchTexture(PIPE_TEXTURE_FILENAME));
  obstacle.top.setFillColor(BACKGROUND_COLOR);
  obstacle.top.setSize({OBSTACLE_WIDTH, topHeight});
  obstacle.top.setOrigin(obstacle.top.getGeometricCenter());
  obstacle.top.setPosition({gConfig.windowSize.x + OBSTACLE_WIDTH / 2, topHeight / 2});

  obstacle.bottom.setTexture(ctx.resources.FetchTexture(PIPE_TEXTURE_FILENAME));
  obstacle.bottom.setFillColor(BACKGROUND_COLOR);
  obstacle.bottom.setSize({OBSTACLE_WIDTH, bottomHeight});
  obstacle.bottom.setOrigin(obstacle.bottom.getGeometricCenter());
  obstacle.bottom.setPosition({gConfig.windowSize.x + OBSTACLE_WIDTH / 2,
                               gConfig.windowSize.y - bottomHeight / 2});
  obstacle.bottom.setRotation(sf::degrees(180));
}

void Game::EventGenerationNext() {
  obstacles.clear();

  std::ranges::sort(generation.birds, [](const Bird &a, const Bird &b) {
    return a.timeAlive > b.timeAlive;
  });

  std::array<std::array<float, BIRD_WEIGHT_COUNT>, GENERATION_ELITE_COUNT> eliteWeights;

  for (int i = 0; i < GENERATION_ELITE_COUNT; i++) {
    eliteWeights[i] = generation.birds[i].weights;
  }

  for (int i = 0; i < BIRD_COUNT; i++) {
    EventRestartBird(generation.birds[i]);

    if (i < GENERATION_ELITE_COUNT) {
      continue;
    }

    int eliteIndex = ctx.random.Int(0, GENERATION_ELITE_COUNT - 1);
    const std::array<float, 4> &parentWeights = eliteWeights[eliteIndex];

    for (std::size_t j = 0; j < parentWeights.size(); j++) {
      generation.birds[i].weights[j] = parentWeights[j] + ctx.random.Float(-0.1f, 0.1f);
    }
  }

  EventGenerationNextStats();
  EventObstacleSpawn();

  clock.restart();
}

void Game::EventGenerationNextStats() {
  generation.index++;
  generation.indexText.setString("Generation: " + std::to_string(generation.index));

  generation.birdCount = (int)generation.birds.size();
  generation.birdCountText.setString("Birds: " + std::to_string(generation.birdCount));

  generation.score = 0;
  generation.scoreText.setString("Score: " + std::to_string(generation.score));
}

void Game::HandleCollisions() {
  HandleCollisionsBirds();
  HandleCollisionsObstacle();

  // Sin aves vivas, el jugador pierde o la IA evoluciona
  if (generation.birdCount == 0) {
    if (mode == Mode::Player) {
      EventGameOver();
    } else {
      EventGenerationNext();
    }
  }
}

void Game::HandleCollisionsBirds() {
  for (auto &bird : generation.birds) {
    if (bird.alive && ShouldBirdDie(bird)) {
      ResolveCollisionBird(bird);
    }
  }
}

void Game::ResolveCollisionBird(Bird &bird) {
  bird.alive = false;
  bird.timeAlive = clock.getElapsedTime().asSeconds();

  generation.birdCount--;
  generation.birdCountText.setString("Birds: " + std::to_string(generation.birdCount));
}

void Game::HandleCollisionsObstacle() {
  if (obstacles[0].top.getPosition().x + obstacles[0].top.getSize().x / 2 < 0) {
    ResolveCollisionObstacle();
  }
}

void Game::ResolveCollisionObstacle() {
  obstacles.erase(obstacles.begin());
}

float Game::GetSigmoid(float value) const {
  return 1 / (1 + std::exp(-value));
}

bool Game::ShouldBirdJump(const Bird &bird) const {
  const Obstacle &closest = obstacles[bird.targetObstacleIndex];

  float topLeftX = closest.top.getPosition().x - closest.top.getSize().x / 2;
  float topBottomY = closest.top.getPosition().y + closest.top.getSize().y / 2;
  float bottomTopY = closest.bottom.getPosition().y - closest.bottom.getSize().y / 2;

  float birdRightX = bird.shape.getPosition().x + bird.shape.getSize().x / 2;
  float birdTopY = bird.shape.getPosition().y - bird.shape.getSize().y / 2;
  float birdBottomY = bird.shape.getPosition().y + bird.shape.getSize().y / 2;

  std::array<float, 4> inputs = {topLeftX - birdRightX,
                                 topBottomY - birdTopY,
                                 bottomTopY - birdBottomY,
                                 bird.velocity.y};

  float value = std::inner_product(inputs.begin(), inputs.end(), bird.weights.begin(), 0.f);

  return GetSigmoid(value) > 0.5f;
}

bool Game::ShouldBirdDie(const Bird &bird) const {
  const Obstacle &closest = obstacles[bird.targetObstacleIndex];

  return IsOutsideWindowBottom(bird.shape) || IsOutsideWindowTop(bird.shape) ||
         Intersects(bird.shape, closest.top) || Intersects(bird.shape, closest.bottom);
}

bool Game::ShouldObstacleSpawn() const {
  return gConfig.windowSize.x - obstacles.back().top.getPosition().x >= OBSTACLE_SPAWN_DISTANCE;
}

void Game::Render() const {
  for (const auto &layer : backgroundLayers) {
    ctx.renderer.Draw(layer.shape);
  }

  // El menú solo muestra el fondo y los botones
  if (screen == Screen::Menu) {
    RenderMenu();
    return;
  }

  for (const auto &bird : generation.birds) {
    if (bird.alive) {
      ctx.renderer.Draw(bird.shape);
    }
  }

  for (const auto &obstacle : obstacles) {
    ctx.renderer.Draw(obstacle.top);
    ctx.renderer.Draw(obstacle.bottom);
  }

  // Generación y aves vivas solo importan en automático
  if (mode == Mode::AI) {
    ctx.renderer.Draw(generation.indexText);
    ctx.renderer.Draw(generation.birdCountText);
  }
  ctx.renderer.Draw(generation.scoreText);

  if (screen == Screen::GameOver) {
    RenderGameOver();
  }
}

void Game::OnPause(bool paused) {
  audioGroup.SetPaused(paused); // El audio sigue la pausa del motor

  if (paused) {
    clock.stop();
  } else {
    clock.start();
  }
}

// Apaga el audio al cambiar o reiniciar la escena
void Game::OnCleanup() {
  audioGroup.StopAll();
}

// Coloca los dos botones del menú, uno debajo del otro
void Game::InitMenu() {
  InitMenuButton(playerButton, L"JUGAR SOLO", 0.45f);
  InitMenuButton(aiButton, L"AUTOMÁTICO", 0.60f);
}

// Viste un botón centrado en horizontal a la altura indicada
void Game::InitMenuButton(MenuButton &button, const sf::String &text, float yRatio) {
  const sf::Vector2f center(gConfig.windowSize.x / 2.f, gConfig.windowSize.y * yRatio);

  button.shape.setSize(MENU_BUTTON_SIZE);
  button.shape.setOrigin(button.shape.getGeometricCenter());
  button.shape.setPosition(center);
  button.shape.setFillColor(MENU_BUTTON_COLOR);
  button.shape.setOutlineColor(MENU_TEXT_COLOR);
  button.shape.setOutlineThickness(-2); // Borde hacia adentro

  button.label.setString(text);
  button.label.setCharacterSize(MENU_BUTTON_TEXT_SIZE);
  button.label.setFillColor(MENU_TEXT_COLOR);
  button.label.setOrigin(button.label.getLocalBounds().getCenter());
  button.label.setPosition(center);
}

// El clic izquierdo elige modo, salta o reintenta
void Game::OnEvent(const sf::Event &event) {
  const auto *click = event.getIf<sf::Event::MouseButtonPressed>();
  if (!click || click->button != sf::Mouse::Button::Left) {
    return;
  }

  switch (screen) {
  case Screen::Menu:
    if (const auto selected = FindModeHovered()) {
      StartMatch(*selected);
    }
    break;
  case Screen::Playing:
    if (mode == Mode::Player) {
      EventBirdJump(generation.birds[0]);

      if (jumpSound) {
        audioGroup.Play(*jumpSound, true); // true = desde el inicio en cada salto
      }
    }
    break;
  case Screen::GameOver:
    if (gameOverCooldown.IsOver()) {
      StartMatch(Mode::Player);
    }
    break;
  }
}

// Resalta el botón que está bajo el puntero
void Game::UpdateMenu() {
  const sf::Vector2f cursor = ctx.cursor.GetPosition();

  for (MenuButton *button : {&playerButton, &aiButton}) {
    button->shape.setFillColor(Contains(button->shape, cursor) ? MENU_BUTTON_HOVER_COLOR : MENU_BUTTON_COLOR);
  }
}

// Impulso hacia arriba, compartido por el clic y la IA
void Game::EventBirdJump(Bird &bird) {
  bird.velocity.y = -BIRD_JUMP_FORCE;
}

// Congela la partida y arranca la espera del reintento
void Game::EventGameOver() {
  screen = Screen::GameOver;
  gameOverCooldown.Restart();
}

// Modo del botón bajo el puntero, si hay alguno
std::optional<Mode> Game::FindModeHovered() const {
  const sf::Vector2f cursor = ctx.cursor.GetPosition();

  if (Contains(playerButton.shape, cursor)) {
    return Mode::Player;
  }

  if (Contains(aiButton.shape, cursor)) {
    return Mode::AI;
  }

  return std::nullopt;
}

// Título y botones de modo
void Game::RenderMenu() const {
  DrawCenteredText(L"ELIGE MODO", MENU_TITLE_SIZE, 0.25f);

  ctx.renderer.Draw(playerButton.shape);
  ctx.renderer.Draw(playerButton.label);
  ctx.renderer.Draw(aiButton.shape);
  ctx.renderer.Draw(aiButton.label);
}

// Capa oscura con el puntaje y cómo seguir
void Game::RenderGameOver() const {
  sf::RectangleShape backdrop(gConfig.windowSize);
  backdrop.setFillColor(SCREEN_BACKDROP_COLOR);
  ctx.renderer.Draw(backdrop);

  DrawCenteredText(L"GAME OVER", MENU_TITLE_SIZE, 0.35f);
  DrawCenteredText(L"Score: " + std::to_wstring(generation.score), MENU_BUTTON_TEXT_SIZE, 0.50f);
  DrawCenteredText(L"CLIC = REINTENTAR     R = MENÚ", SCREEN_HINT_SIZE, 0.65f);
}

// Texto centrado en horizontal a la altura indicada
void Game::DrawCenteredText(const sf::String &value, unsigned int size, float yRatio) const {
  sf::Text text(GetDefaultFont(), value, size);
  text.setFillColor(MENU_TEXT_COLOR);
  text.setOutlineThickness(2);
  text.setOrigin(text.getLocalBounds().getCenter());
  text.setPosition({gConfig.windowSize.x / 2.f, gConfig.windowSize.y * yRatio});
  ctx.renderer.Draw(text);
}
