// Copyright (c) 2026 Carlos Cortina

#include "SpaceFighter.h"
#include "Config/SpaceFighterConfig.h"

using namespace SpaceFighter;

// Se crea una sola vez, al abrir el motor
Game::Game(EngineContext &context) : Scene(context),
                                     laserSound(*ctx.resources.FetchSound(LASER_SOUND_FILENAME)),
                                     explosionSound(*ctx.resources.FetchSound(EXPLOSION_SOUND_FILENAME)),
                                     music(*ctx.resources.FetchMusic(SPACE_MUSIC_FILENAME)) {
  InitAssets();
  InitPlayer();
  InitStats();
  InitMusic();
}

// Carga el cielo y los modelos
void Game::InitAssets() {
  assets.skybox = ctx.resources.FetchSkybox(SKYBOX_FOLDER);
  assets.spaceship = ctx.resources.FetchModel(SPACESHIP_MODEL_FILENAME); // La tuya y la de los enemigos
  assets.cube = ctx.resources.FetchModel(CUBE_MODEL_FILENAME);
  assets.bullet = ctx.resources.FetchModel(BULLET_MODEL_FILENAME);
}

// Prepara las esperas y la cabina
void Game::InitPlayer() {
  player.shootCooldown.SetDuration(PLAYER_LASER_COOLDOWN_DURATION);
  player.shieldCooldown.SetDuration(PLAYER_SHIELD_COOLDOWN_DURATION);

  player.cockpit.setTexture(ctx.resources.FetchTexture(COCKPIT_TEXTURE_FILENAME));
  player.cockpit.setSize(gConfig.windowSize);
}

// Color, borde y lugar de los textos
void Game::InitStats() {
  stats.finalCooldown.SetDuration(STATS_FINAL_COOLDOWN_DURATION); // Cuánto dura la partida

  stats.livesText.setFillColor(STATS_LIVES_TEXT_COLOR);
  stats.scoreText.setFillColor(STATS_SCORE_TEXT_COLOR);
  stats.finalCooldownText.setFillColor(STATS_COOLDOWN_TEXT_COLOR);
  stats.highScoreText.setFillColor(STATS_HIGH_SCORE_TEXT_COLOR);

  stats.livesText.setOutlineThickness(2);
  stats.scoreText.setOutlineThickness(2);
  stats.finalCooldownText.setOutlineThickness(2);
  stats.highScoreText.setOutlineThickness(2);

  stats.livesText.setPosition({15, 90});
  stats.scoreText.setPosition({15, 130});
  stats.finalCooldownText.setPosition({15, 170});
  stats.highScoreText.setPosition({15, 210});
}

// La música se repite sin parar
void Game::InitMusic() {
  music.setVolume(MUSIC_VOLUME);
  music.setLooping(true);
}

// Empieza la partida, también al reiniciar
void Game::Start() {
  ctx.renderer.SetBloom(false); // Desactivar Bloom dentro del juego
  ctx.cursor.SetVisible(false);
  ctx.cursor.SetGrabbed(true); // El mouse no se sale de la ventana

  BindInputs();
  bullets.clear();

  StartPlayer();
  StartCamera();
  StartCubes();
  StartEnemies();
  StartLights();
  StartStats();
  StartMusic();
}

// Qué tecla o botón hace cada acción
void Game::BindInputs() {
  ctx.input.Bind(MoveForward, Input::Keyboard{sf::Keyboard::Scan::W});
  ctx.input.Bind(MoveBackward, Input::Keyboard{sf::Keyboard::Scan::S});
  ctx.input.Bind(MoveLeft, Input::Keyboard{sf::Keyboard::Scan::A});
  ctx.input.Bind(MoveRight, Input::Keyboard{sf::Keyboard::Scan::D});
  ctx.input.Bind(MoveUp, Input::Keyboard{sf::Keyboard::Scan::Space});
  ctx.input.Bind(MoveDown, Input::Keyboard{sf::Keyboard::Scan::LControl});
  ctx.input.Bind(RollLeft, Input::Keyboard{sf::Keyboard::Scan::Q});
  ctx.input.Bind(RollRight, Input::Keyboard{sf::Keyboard::Scan::E});
  ctx.input.Bind(Boost, Input::Keyboard{sf::Keyboard::Scan::LShift});
  ctx.input.Bind(Shoot, Input::Mouse{sf::Mouse::Button::Left});

  // Lo mismo con el primer control
  ctx.input.Bind(MoveForward, Input::Axis{sf::Joystick::Axis::Y, -0.5f, 0});
  ctx.input.Bind(MoveBackward, Input::Axis{sf::Joystick::Axis::Y, 0.5f, 0});
  ctx.input.Bind(MoveLeft, Input::Axis{sf::Joystick::Axis::X, -0.5f, 0});
  ctx.input.Bind(MoveRight, Input::Axis{sf::Joystick::Axis::X, 0.5f, 0});
  ctx.input.Bind(MoveUp, Input::Gamepad{GamepadButton::South, 0});
  ctx.input.Bind(MoveDown, Input::Gamepad{GamepadButton::East, 0});
  ctx.input.Bind(Boost, Input::Gamepad{GamepadButton::L2, 0});
  ctx.input.Bind(Shoot, Input::Gamepad{GamepadButton::R2, 0});
  ctx.input.Bind(RollLeft, Input::Gamepad{GamepadButton::L1, 0});
  ctx.input.Bind(RollRight, Input::Gamepad{GamepadButton::R1, 0});
}

// Empieza en el centro y en primera persona
void Game::StartPlayer() {
  EventPlayerSpawn();

  player.firstPerson = true;
}

// Empieza donde está la nave
void Game::StartCamera() {
  camera.transform = {};
}

// Reparte los cubos por el mapa
void Game::StartCubes() {
  cubes.clear(); // Quita los de la partida anterior

  for (int i = 0; i < CUBE_COUNT; i++) {
    auto &cube = cubes.emplace_back();

    cube.transform.position = GetRandomPoint(CUBE_SPAWN_RADIUS);
    cube.transform.scale = {2, 2, 2};
    cube.direction = GetRandomDirection();
    cube.level = ctx.random.Int(0, 2); // Decide la velocidad y el color
    cube.speed = CUBE_SPEED * (cube.level + 1);
    cube.color = CUBE_COLORS[cube.level];
  }
}

// Le da una órbita a cada enemigo
void Game::StartEnemies() {
  enemies.clear();

  for (int i = 0; i < ENEMY_COUNT; i++) {
    auto &enemy = enemies.emplace_back();

    enemy.transform.scale = SPACESHIP_SCALE;
    enemy.center = GetRandomPoint(ENEMY_SPAWN_RADIUS);
    enemy.axis = GetRandomDirection(); // La línea sobre la que gira
    enemy.radius = ctx.random.Float(ENEMY_ORBIT_RADIUS_MIN, ENEMY_ORBIT_RADIUS_MAX);
    enemy.angle = ctx.random.Angle(sf::degrees(0), sf::degrees(360)); // En qué parte de la vuelta empieza
    enemy.speed = ctx.random.Float(ENEMY_ORBIT_SPEED_MIN, ENEMY_ORBIT_SPEED_MAX); // Grados por segundo
  }
}

// El sol y la linterna de la nave
void Game::StartLights() {
  lights.clear();

  auto &sun = lights.emplace_back();
  sun.type = LightType::Directional;
  sun.direction = glm::normalize(glm::vec3(1, -0.6f, 0.8f)); // Viene de la estrella del cielo
  sun.color = {1, 1, 1};
  sun.intensity = 0.9f;

  // Va de última, UpdatePlayerSpotLight la busca ahí
  auto &spot = lights.emplace_back();
  spot.type = LightType::Spot;
  spot.color = {0.3f, 0.6f, 1};
  spot.intensity = 3;
  spot.range = 25; // En Spot son grados
}

// Vidas, puntos y reloj desde cero
void Game::StartStats() {
  stats.lives = PLAYER_LIVES;
  stats.score = 0;
  stats.highScore = ctx.save.Get<int>(STATS_HIGH_SCORE_KEY); // 0 si aún no hay récord
  stats.finalCooldown.Restart();

  stats.livesText.setString("Lives : " + std::to_string(stats.lives));
  stats.scoreText.setString("Score : " + std::to_string(stats.score));
  stats.highScoreText.setString("Best : " + std::to_string(stats.highScore));
}

// Suena desde el principio
void Game::StartMusic() {
  music.play();
}

// El mouse gira la nave, C y L3 cambian la vista
void Game::OnEvent(const sf::Event &event) {
  if (auto mouse = event.getIf<sf::Event::MouseMovedRaw>()) {
    glm::vec3 eulers(mouse->delta.y, mouse->delta.x, 0); // Arriba y abajo gira en X, a los lados en Y
    RotateLocal(player.transform, eulers * PLAYER_ROTATE_SPEED); // Sin deltaTime, delta ya es lo que se movió
  }

  if (auto keyboard = event.getIf<sf::Event::KeyPressed>()) {
    if (keyboard->scancode == sf::Keyboard::Scan::C) {
      player.firstPerson = !player.firstPerson;
    }
  }

  if (auto joystick = event.getIf<sf::Event::JoystickButtonPressed>()) {
    if (Input::HardwareToLogical(joystick->button, joystick->joystickId) == GamepadButton::L3) {
      player.firstPerson = !player.firstPerson;
    }
  }
}

// Corre en cada frame
void Game::Update() {
  // Mientras lo presiones, dispara cada cierto tiempo
  if (ctx.input.Pressed(Shoot) && player.shootCooldown.IsOver()) {
    EventPlayerShoot();
    player.shootCooldown.Restart();
  }

  UpdatePlayer();
  UpdateCamera();
  UpdateCubes();
  UpdateEnemies();
  UpdateBullets();
  UpdateStats();

  HandleCollisions();

  // Se acabó el tiempo, empieza otra partida
  if (stats.finalCooldown.IsOver()) {
    ctx.scenes.RestartCurrentScene();
  }
}

// Todo lo de la nave
void Game::UpdatePlayer() {
  UpdatePlayerRotation();
  UpdatePlayerRoll();
  UpdatePlayerMovement();
  UpdatePlayerSpotLight();
  UpdatePlayerCockpit();
}

// Gira con la palanca derecha del control
void Game::UpdatePlayerRotation() {
  // SFML da de -100 a 100, aquí queda de -1 a 1
  sf::Vector2f direction(
      sf::Joystick::getAxisPosition(0, sf::Joystick::Axis::Z) / 100,
      sf::Joystick::getAxisPosition(0, sf::Joystick::Axis::R) / 100);

  // Ignora la palanca casi quieta
  if (direction.length() >= gConfig.joystickDeadzone) {
    // Más suave cerca del centro
    glm::vec3 rotation(direction.y * std::abs(direction.y), direction.x * std::abs(direction.x), 0);
    RotateLocal(player.transform, rotation * PLAYER_ROTATE_JOYSTICK_SPEED * ctx.time.GetDeltaTime());
  }
}

// Inclina la nave hacia los lados
void Game::UpdatePlayerRoll() {
  float roll = 0;

  if (ctx.input.Pressed(RollLeft)) {
    roll++;
  }
  if (ctx.input.Pressed(RollRight)) {
    roll--;
  }

  float angle = glm::radians(roll * PLAYER_ROLL_SPEED * ctx.time.GetDeltaTime());
  // Gira sobre la línea hacia donde mira
  glm::quat rotation = glm::angleAxis(angle, player.transform.GetForward());

  player.transform.rotation = glm::normalize(rotation * player.transform.rotation);
}

// Empuja la nave hacia donde digan las teclas
void Game::UpdatePlayerMovement() {
  glm::vec3 direction(0);

  if (ctx.input.Pressed(MoveForward)) {
    direction += player.transform.GetForward();
  }
  if (ctx.input.Pressed(MoveBackward)) {
    direction -= player.transform.GetForward();
  }
  if (ctx.input.Pressed(MoveRight)) {
    direction += player.transform.GetRight();
  }
  if (ctx.input.Pressed(MoveLeft)) {
    direction -= player.transform.GetRight();
  }
  if (ctx.input.Pressed(MoveUp)) {
    direction += player.transform.GetUp();
  }
  if (ctx.input.Pressed(MoveDown)) {
    direction -= player.transform.GetUp();
  }

  if (direction != glm::vec3(0)) {
    float thrust = ctx.input.Pressed(Boost) ? PLAYER_MOVE_SPEED_BOOST : PLAYER_MOVE_SPEED;
    // En diagonal no va más rápido
    player.velocity += glm::normalize(direction) * thrust * ctx.time.GetDeltaTime();
  }

  // Se frena sola, en un segundo queda el 25%
  player.velocity *= std::pow(PLAYER_MOVE_DAMPING, ctx.time.GetDeltaTime());
  player.transform.position += player.velocity * ctx.time.GetDeltaTime();
}

// Sigue a la nave con un poco de retraso
void Game::UpdateCamera() {
  glm::vec3 target = player.transform.position;

  // En tercera persona va arriba y detrás
  if (!player.firstPerson) {
    float zOffset = CAMERA_TPS_Z_OFFSET_IDLE;

    // Al avanzar se aleja, y más con turbo
    if (ctx.input.Pressed(MoveForward) && !ctx.input.Pressed(MoveBackward)) {
      zOffset = ctx.input.Pressed(Boost) ? CAMERA_TPS_Z_OFFSET_BOOST : CAMERA_TPS_Z_OFFSET_MOVE;
    }

    target += player.transform.GetUp() * CAMERA_TPS_Y_OFFSET;
    target -= player.transform.GetForward() * zOffset;
  }

  // Qué parte del camino avanza, 1 es llegar
  float speed = std::min(CAMERA_FOLLOW_SPEED * ctx.time.GetDeltaTime(), 1.f);

  camera.transform.position += (target - camera.transform.position) * speed;
  // Lo mismo con el giro
  camera.transform.rotation = glm::slerp(camera.transform.rotation, player.transform.rotation, speed);
}

// La linterna apunta a donde mira la cámara
void Game::UpdatePlayerSpotLight() {
  auto &spot = lights.back();

  spot.position = player.firstPerson ? camera.transform.position : player.transform.position;
  spot.direction = camera.transform.GetForward();
}

// El color de la cabina avisa si hay peligro
void Game::UpdatePlayerCockpit() {
  // Azul mientras dura el escudo
  if (!player.shieldCooldown.IsOver()) {
    player.cockpit.setFillColor(PLAYER_COCKPIT_SHIELD_COLOR);
    return;
  }

  // 0 en el centro del mapa, 1 en el límite
  float t = glm::clamp(glm::length(player.transform.position) / PLAYER_MAP_LIMIT_RADIUS, 0.f, 1.f);

  sf::Color safe = PLAYER_COCKPIT_SAFE_COLOR;
  sf::Color danger = PLAYER_COCKPIT_DANGER_COLOR;

  // Pasa de verde a rojo según t
  player.cockpit.setFillColor({std::uint8_t(safe.r + (danger.r - safe.r) * t),
                               std::uint8_t(safe.g + (danger.g - safe.g) * t),
                               std::uint8_t(safe.b + (danger.b - safe.b) * t)});
}

// Mueve los cubos y los devuelve en el borde
void Game::UpdateCubes() {
  for (auto &cube : cubes) {
    cube.transform.position += cube.direction * cube.speed * ctx.time.GetDeltaTime();

    glm::vec3 position = cube.transform.position;
    bool outside = glm::dot(position, position) > std::pow(CUBE_SPAWN_RADIUS, 2);

    // Solo si va hacia afuera, o se queda temblando en el borde
    if (outside && glm::dot(position, cube.direction) > 0) {
      cube.direction *= -1;
    }
  }
}

// Cada enemigo da vueltas en su órbita
void Game::UpdateEnemies() {
  for (auto &enemy : enemies) {
    enemy.angle += sf::degrees(enemy.speed) * ctx.time.GetDeltaTime();

    glm::vec3 radial = glm::normalize(glm::cross(enemy.axis, {0, 1, 0})) * enemy.radius; // Del centro a la órbita
    glm::vec3 orbit = glm::angleAxis(enemy.angle.asRadians(), enemy.axis) * radial; // La misma línea, ya girada
    glm::vec3 forward = glm::normalize(glm::cross(orbit, enemy.axis)); // Va al revés, quatLookAt apunta la cola
    glm::vec3 up = enemy.axis.y < 0 ? -enemy.axis : enemy.axis; // Con {0, 1, 0} se voltean de golpe al subir

    enemy.transform.position = enemy.center + orbit;
    enemy.transform.rotation = glm::quatLookAt(forward, up);
  }
}

// Las balas van derecho
void Game::UpdateBullets() {
  for (auto &bullet : bullets) {
    bullet.transform.position += bullet.transform.GetForward() * BULLET_SPEED * ctx.time.GetDeltaTime();
  }
}

// Los segundos que quedan
void Game::UpdateStats() {
  float time = STATS_FINAL_COOLDOWN_DURATION - stats.finalCooldown.GetElapsedTime();
  // Hacia arriba, el 0 sale solo al final
  stats.finalCooldownText.setString("Time : " + std::to_string((int)std::ceil(time)));
}

// Aparece en el centro, quieto y con escudo
void Game::EventPlayerSpawn() {
  player.transform = {};
  player.transform.scale = SPACESHIP_SCALE;
  player.velocity = {};
  player.shootCooldown.Restart();
  player.shieldCooldown.Restart();
}

// Crea una bala que va hacia la mira
void Game::EventPlayerShoot() {
  laserSound.play();

  // En primera persona sale de la cámara, en tercera de la nave
  const Transform &origin = player.firstPerson ? camera.transform : player.transform;
  glm::vec3 start = origin.position + origin.GetForward() * 5.f - origin.GetUp() * 3.f; // Un poco adelante y abajo

  glm::vec3 direction = camera.transform.GetForward();
  float startDepth = glm::dot(start - camera.transform.position, direction) + 1; // Lo que esté más atrás no cuenta
  float targetDepth = startDepth + BULLET_RANGE; // Si no hay nada en la mira, va hasta aquí

  // Si hay algo en la mira, la bala va hasta ahí
  const auto aimAt = [&](glm::vec3 position, float radius) {
    glm::vec3 toTarget = position - camera.transform.position;
    float depth = glm::dot(toTarget, direction); // Qué tan adelante está
    glm::vec3 offset = toTarget - direction * depth; // Qué tan lejos le pasa la mira

    if (depth > startDepth && depth < targetDepth && glm::length(offset) < radius) {
      targetDepth = depth;
    }
  };

  for (const auto &cube : cubes) {
    aimAt(cube.transform.position, CUBE_HITBOX_RADIUS);
  }
  for (const auto &enemy : enemies) {
    aimAt(enemy.transform.position, ENEMY_HITBOX_RADIUS);
  }

  glm::vec3 target = camera.transform.position + direction * targetDepth;

  auto &bullet = bullets.emplace_back();
  bullet.transform.position = start;
  bullet.transform.rotation = glm::quatLookAtLH(glm::normalize(target - start), camera.transform.GetUp()); // La punta hacia la mira
  bullet.transform.scale = BULLET_SCALE;
  bullet.alive = true;
}

// Pierde una vida y vuelve al centro
void Game::EventPlayerDead() {
  explosionSound.play();

  stats.lives--;
  stats.livesText.setString("Lives : " + std::to_string(stats.lives));

  EventPlayerSpawn(); // También en la última, para tener escudo

  if (stats.lives == 0) {
    LOG_INFO("You Lose!");
    ctx.scenes.RestartCurrentScene();
  }
}

// Suma un punto y el cubo aparece en otro lugar
void Game::EventCubeDead(Cube &cube) {
  cube.transform.position = GetRandomPoint(CUBE_SPAWN_RADIUS);
  cube.direction = GetRandomDirection();

  stats.score++;
  stats.scoreText.setString("Score : " + std::to_string(stats.score));

  // Nuevo récord, se guarda al momento
  if (stats.score > stats.highScore) {
    stats.highScore = stats.score;
    stats.highScoreText.setString("Best : " + std::to_string(stats.highScore));
    ctx.save.Set(STATS_HIGH_SCORE_KEY, stats.highScore);
  }
}

// Suena la explosión y el enemigo vuelve en otra órbita
void Game::EventEnemyDead(Enemy &enemy) {
  explosionSound.play();

  enemy.center = GetRandomPoint(ENEMY_SPAWN_RADIUS);
  enemy.angle = ctx.random.Angle(sf::degrees(0), sf::degrees(360));
}

// Con escudo no le pasa nada
void Game::HandleCollisions() {
  HandleCollisionsBullets();

  if (player.shieldCooldown.IsOver()) {
    HandleCollisionsPlayerMap();
  }

  // Otra vez, si acaba de morir ya tiene escudo
  if (player.shieldCooldown.IsOver()) {
    HandleCollisionsPlayerEnemies();
  }
}

// Cada bala destruye lo primero que toque
void Game::HandleCollisionsBullets() {
  for (auto &bullet : bullets) {
    for (auto &cube : cubes) {
      float distance = glm::distance(bullet.transform.position, cube.transform.position);

      if (bullet.alive && distance < CUBE_HITBOX_RADIUS) {
        bullet.alive = false;
        EventCubeDead(cube);
      }
    }

    for (auto &enemy : enemies) {
      float distance = glm::distance(bullet.transform.position, enemy.transform.position);

      if (bullet.alive && distance < ENEMY_HITBOX_RADIUS) {
        bullet.alive = false;
        EventEnemyDead(enemy);
      }
    }
  }

  // Quita las que chocaron y las que se fueron lejos
  std::erase_if(bullets, [&](const Bullet &bullet) {
    return !bullet.alive || glm::distance(bullet.transform.position, player.transform.position) > BULLET_RANGE;
  });
}

// Muere si se sale del mapa
void Game::HandleCollisionsPlayerMap() {
  glm::vec3 position = player.transform.position;

  // Compara al cuadrado para no sacar la raíz
  if (glm::dot(position, position) > std::pow(PLAYER_MAP_LIMIT_RADIUS, 2)) {
    EventPlayerDead();
  }
}

// Muere si toca a un enemigo
void Game::HandleCollisionsPlayerEnemies() {
  for (auto &enemy : enemies) {
    glm::vec3 direction = enemy.transform.position - player.transform.position;

    if (glm::dot(direction, direction) < std::pow(ENEMY_HITBOX_RADIUS, 2)) {
      EventPlayerDead();
      return; // Una sola vida, aunque toque a dos
    }
  }
}

// Hacia cualquier lado, de largo 1
glm::vec3 Game::GetRandomDirection() const {
  return glm::normalize(glm::vec3(
      ctx.random.Float(-1, 1),
      ctx.random.Float(-1, 1),
      ctx.random.Float(-1, 1)));
}

// Un punto cualquiera dentro de una esfera
glm::vec3 Game::GetRandomPoint(float radius) const {
  return GetRandomDirection() * std::cbrt(ctx.random.Float(0, 1)) * radius; // Sin cbrt se amontonan en el centro
}

// Gira con los ejes de la nave, no con los del mundo
void Game::RotateLocal(Transform &transform, glm::vec3 eulers) const {
  glm::vec3 angles = glm::radians(eulers);

  transform.rotation = glm::angleAxis(angles.x, transform.GetRight()) * transform.rotation; // Sube o baja la punta
  transform.rotation = glm::angleAxis(angles.y, transform.GetUp()) * transform.rotation; // Gira a los lados
  transform.rotation = glm::angleAxis(angles.z, transform.GetForward()) * transform.rotation; // Se inclina

  transform.rotation = glm::normalize(transform.rotation); // Evita que el error se vaya sumando
}

// Primero el 3D, y encima la cabina y los textos
void Game::Render() const {
  std::vector<Light> sceneLights = lights;

  // Cada bala alumbra, o se ve negra cuando el sol le da por debajo
  for (const auto &bullet : bullets) {
    auto &light = sceneLights.emplace_back();
    light.type = LightType::Point;
    light.position = bullet.transform.position + bullet.transform.GetUp() * 3.f;
    light.color = {0.4f, 0.8f, 1};
    light.intensity = 4;
    light.range = 30;
  }

  ctx.renderer3D.Begin3D(camera, *assets.skybox, sceneLights);

  // En primera persona tu nave no se dibuja
  if (!player.firstPerson) {
    ctx.renderer3D.Draw(*assets.spaceship, player.transform);
  }

  for (const auto &cube : cubes) {
    ctx.renderer3D.Draw(*assets.cube, cube.transform, cube.color);
  }

  for (const auto &enemy : enemies) {
    ctx.renderer3D.Draw(*assets.spaceship, enemy.transform);
  }

  for (const auto &bullet : bullets) {
    ctx.renderer3D.Draw(*assets.bullet, bullet.transform);
  }

  ctx.renderer3D.End3D();

  // La cabina solo se ve en primera persona
  if (player.firstPerson) {
    ctx.renderer.Draw(player.cockpit);
  } else {
    sf::RectangleShape crosshair = player.cockpit;
    crosshair.setTextureRect({{370, 370}, {60, 60}});
    crosshair.setSize({60, 60});
    crosshair.setPosition(gConfig.windowSize / 2.f - sf::Vector2f(30, 30));
    ctx.renderer.Draw(crosshair);
  }
  ctx.renderer.Draw(stats.livesText);
  ctx.renderer.Draw(stats.scoreText);
  ctx.renderer.Draw(stats.finalCooldownText);
  ctx.renderer.Draw(stats.highScoreText);
}

// En pausa no corre ningún tiempo
void Game::OnPause(bool paused) {
  if (paused) {
    player.shootCooldown.Stop();
    player.shieldCooldown.Stop();
    stats.finalCooldown.Stop();
    music.pause();
  } else {
    player.shootCooldown.Start();
    player.shieldCooldown.Start();
    stats.finalCooldown.Start();
    music.play();
  }
}

// Al salir o reiniciar. La explosión termina sola
void Game::OnCleanup() {
  music.stop();
}
