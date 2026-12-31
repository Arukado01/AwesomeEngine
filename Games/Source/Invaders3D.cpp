// Copyright (c) 2026 Carlos Cortina

#include "Invaders3D.h"

using namespace Invaders3D;

Game::Game(EngineContext &context) : Scene(context),
                                     laserSound(*ctx.resources.FetchSound(LASER_SOUND_FILENAME)),
                                     enemyLaserSound(*ctx.resources.FetchSound(LASER_SOUND_FILENAME)),
                                     explosionSound(*ctx.resources.FetchSound(EXPLOSION_SOUND_FILENAME)) {
  InitAssets();
  InitPlayer();
  InitWave();
  InitStats();
  InitSounds();
}

void Game::InitAssets() {
  assets.skybox = ctx.resources.FetchSkybox(SKYBOX_FOLDER);
  assets.spaceship = ctx.resources.FetchModel(SPACESHIP_MODEL_FILENAME);
  assets.alien = ctx.resources.FetchModel(ALIEN_MODEL_FILENAME);
  assets.bullet = ctx.resources.FetchModel(BULLET_MODEL_FILENAME);
  assets.cube = ctx.resources.FetchModel(CUBE_MODEL_FILENAME);
}

void Game::InitPlayer() {
  player.shootCooldown.SetDuration(PLAYER_SHOOT_COOLDOWN_DURATION);
}

void Game::InitWave() {
  wave.shootCooldown.SetDuration(WAVE_SHOOT_COOLDOWN_DURATION);
}

void Game::InitStats() {
  stats.scoreText.setFillColor(STATS_SCORE_TEXT_COLOR);
  stats.livesText.setFillColor(STATS_LIVES_TEXT_COLOR);
  stats.highScoreText.setFillColor(STATS_HIGH_SCORE_TEXT_COLOR);

  stats.scoreText.setPosition({20, 20});
  stats.livesText.setPosition({20, 55});
  stats.highScoreText.setPosition({20, 90});
}

void Game::InitSounds() {
  enemyLaserSound.setPitch(ENEMY_LASER_SOUND_PITCH);
  enemyLaserSound.setVolume(ENEMY_LASER_SOUND_VOLUME);
}

void Game::Start() {
  screen = Screen::Playing;
  ctx.renderer.SetBloom(false);
  ctx.cursor.SetVisible(false);

  BindInputs();
  bullets.clear();

  StartPlayer();
  StartCamera();
  StartWave();
  StartBunkers();
  StartLights();
  StartStats();
}

void Game::BindInputs() {
  ctx.input.Bind(MoveLeft, Input::Keyboard{sf::Keyboard::Scan::A});
  ctx.input.Bind(MoveRight, Input::Keyboard{sf::Keyboard::Scan::D});
  ctx.input.Bind(Shoot, Input::Keyboard{sf::Keyboard::Scan::Space});
}

void Game::OnEvent(const sf::Event &event) {
  if (screen == Screen::Playing) {
    return;
  }

  if (const auto *key = event.getIf<sf::Event::KeyPressed>();
      key && key->scancode == sf::Keyboard::Scan::Enter) {
    ctx.scenes.RestartCurrentScene();
  }
}

void Game::StartPlayer() {
  player.transform = {};
  player.shootCooldown.Restart();
}

void Game::StartCamera() {
  camera.transform.position = CAMERA_POSITION;
  camera.transform.rotation = glm::angleAxis(glm::radians(CAMERA_ANGLE), glm::vec3(1, 0, 0));
}

void Game::StartWave() {
  wave.enemies.clear();
  wave.direction = 1;
  wave.speed = WAVE_SPEED;
  wave.shootCooldown.Restart();

  for (int x = 0; x < WAVE_COUNT.x; x++) {
    auto &col = wave.enemies.emplace_back();

    for (int z = WAVE_COUNT.y - 1; z >= 0; z--) {
      auto &enemy = col.emplace_back();

      float column = x - (WAVE_COUNT.x - 1) / 2.f;
      enemy.transform.position = {column * WAVE_SPACING_X, 0, WAVE_START_Z + z * WAVE_SPACING_Z};
      enemy.transform.rotation = glm::angleAxis(glm::radians(180.f), glm::vec3(0, 1, 0));
      enemy.lives = ENEMY_LIVES;
    }
  }
}

void Game::StartBunkers() {
  bunkers.clear();

  for (int i = 0; i < BUNKER_COUNT; i++) {
    auto &bunker = bunkers.emplace_back();

    StartBunker(bunker, i);
  }
}

void Game::StartBunker(Bunker &bunker, int i) {
  float center = (i - (BUNKER_COUNT - 1) / 2.f) * BUNKER_SPACING_X;

  for (int x = 0; x < BUNKER_PART_COUNT.x; x++) {
    for (int z = 0; z < BUNKER_PART_COUNT.y; z++) {
      auto &part = bunker.parts.emplace_back();

      float column = x - (BUNKER_PART_COUNT.x - 1) / 2.f;
      part.transform.position = {center + column * BUNKER_PART_SIZE.x, 0, BUNKER_START_Z + z * BUNKER_PART_SIZE.z};
      part.transform.scale = BUNKER_PART_SIZE / 2.f;
      part.alive = true;
    }
  }
}

void Game::StartLights() {
  lights.clear();

  auto &sun = lights.emplace_back();
  sun.type = LightType::Directional;
  sun.direction = glm::normalize(glm::vec3(1, -0.6f, 0.8f));
  sun.color = {1, 1, 1};
  sun.intensity = 0.8f;
}

void Game::StartStats() {
  stats.score = 0;
  stats.lives = PLAYER_LIVES;
  stats.highScore = ctx.save.Get<int>(STATS_HIGH_SCORE_KEY);

  stats.scoreText.setString("Score: " + std::to_string(stats.score));
  stats.livesText.setString("Lives: " + std::to_string(stats.lives));
  stats.highScoreText.setString("Max Score: " + std::to_string(stats.highScore));
}

void Game::Update() {
  if (screen != Screen::Playing) {
    return;
  }

  if (ctx.input.Pressed(Shoot) && player.shootCooldown.IsOver()) {
    EventPlayerShoot();
    player.shootCooldown.Restart();
  }

  if (wave.shootCooldown.IsOver()) {
    EventEnemyShoot();
    wave.shootCooldown.Restart();
  }

  UpdatePlayer();
  UpdateBullets();
  UpdateWave();

  HandleCollisions();
}

void Game::UpdatePlayer() {
  float side = 0;

  if (ctx.input.Pressed(MoveLeft)) {
    side--;
  }
  if (ctx.input.Pressed(MoveRight)) {
    side++;
  }

  player.transform.position.x += side * PLAYER_SPEED * ctx.time.GetDeltaTime();
  player.transform.position.x = std::clamp(player.transform.position.x, -PLAYER_LIMIT_X, PLAYER_LIMIT_X);
  player.transform.rotation = glm::angleAxis(glm::radians(-PLAYER_ROLL_ANGLE * side), glm::vec3(0, 0, 1));
}

void Game::UpdateBullets() {
  for (auto &bullet : bullets) {
    bullet.transform.position += bullet.transform.GetForward() * bullet.speed * ctx.time.GetDeltaTime();
  }
}

void Game::UpdateWave() {
  bool border = std::ranges::any_of(wave.enemies, [&](const auto &col) {
    return col.back().transform.position.x * wave.direction > WAVE_LIMIT_X;
  });

  if (border) {
    wave.direction *= -1;
  }

  for (auto &col : wave.enemies) {
    for (auto &enemy : col) {
      enemy.transform.position.x += wave.direction * wave.speed * ctx.time.GetDeltaTime();
      enemy.transform.position.z -= border ? WAVE_STEP_Z : 0;
    }
  }
}

void Game::EventPlayerShoot() {
  laserSound.play();

  auto &bullet = bullets.emplace_back();

  bullet.transform = player.transform;
  bullet.transform.position += player.transform.GetForward();
  bullet.speed = PLAYER_BULLET_SPEED;
  bullet.fromEnemy = false;
  bullet.alive = true;
}

void Game::EventPlayerHit() {
  explosionSound.play();

  stats.lives--;
  stats.livesText.setString("Lives: " + std::to_string(stats.lives));

  if (stats.lives == 0) {
    EventGameEnd();
  }
}

void Game::EventEnemyShoot() {
  enemyLaserSound.play();

  const auto &enemy = wave.enemies[ctx.random.Int(0, (int)wave.enemies.size() - 1)].back();
  auto &bullet = bullets.emplace_back();

  bullet.transform = enemy.transform;
  bullet.transform.position += enemy.transform.GetForward();
  bullet.speed = ENEMY_BULLET_SPEED;
  bullet.fromEnemy = true;
  bullet.alive = true;
}

void Game::EventEnemyDead() {
  wave.speed *= WAVE_SPEEDUP_FACTOR;

  stats.score++;
  stats.scoreText.setString("Score: " + std::to_string(stats.score));

  if (stats.score > stats.highScore) {
    stats.highScore = stats.score;
    stats.highScoreText.setString("Max Score: " + std::to_string(stats.highScore));
    ctx.save.Set(STATS_HIGH_SCORE_KEY, stats.highScore);
  }
}

void Game::EventGameEnd() {
  LOG_INFO("You Lose!");
  screen = Screen::GameOver;
}

void Game::HandleCollisions() {
  HandleCollisionsBullets();

  if (wave.enemies.empty()) {
    StartWave();
  }

  HandleCollisionsEnemiesBunker();
}

void Game::HandleCollisionsEnemiesBunker() {
  bool collision = std::ranges::any_of(wave.enemies, [](const auto &col) {
    return col.back().transform.position.z < WAVE_LOSE_Z;
  });

  if (collision) {
    EventGameEnd();
  }
}

void Game::HandleCollisionsBullets() {
  for (auto &bullet : bullets) {
    if (bullet.fromEnemy) {
      HandleCollisionsBulletPlayer(bullet);
    } else {
      HandleCollisionsBulletEnemies(bullet);
    }

    HandleCollisionsBulletBunkers(bullet);
  }

  std::erase_if(bullets, [](const Bullet &bullet) {
    return !bullet.alive || std::abs(bullet.transform.position.z) > BULLET_LIMIT_Z;
  });
}

void Game::HandleCollisionsBulletPlayer(Bullet &bullet) {
  float distance = glm::distance(bullet.transform.position, player.transform.position);

  if (distance < PLAYER_HITBOX_RADIUS) {
    bullet.alive = false;
    EventPlayerHit();
  }
}

void Game::HandleCollisionsBulletEnemies(Bullet &bullet) {
  for (auto &col : wave.enemies) {
    for (auto &enemy : col) {
      float distance = glm::distance(bullet.transform.position, enemy.transform.position);

      if (bullet.alive && distance < ENEMY_HITBOX_RADIUS) {
        explosionSound.play();

        bullet.alive = false;
        enemy.lives--;

        if (enemy.lives == 0) {
          EventEnemyDead();
        }
      }
    }

    std::erase_if(col, [](const Enemy &enemy) { return enemy.lives <= 0; });
  }

  std::erase_if(wave.enemies, [](const auto &col) { return col.empty(); });
}

void Game::HandleCollisionsBulletBunkers(Bullet &bullet) {
  for (auto &bunker : bunkers) {
    for (auto &part : bunker.parts) {
      float distance = glm::distance(bullet.transform.position, part.transform.position);

      if (bullet.alive && distance < BUNKER_PART_SIZE.x) {
        bullet.alive = false;
        part.alive = false;
      }
    }

    std::erase_if(bunker.parts, [](const BunkerPart &part) { return !part.alive; });
  }

  if (std::erase_if(bunkers, [](const Bunker &bunker) { return bunker.parts.empty(); }) > 0) {
    EventPlayerHit();
  }
}

void Game::Render() const {
  if (!assets.skybox || !assets.spaceship || !assets.alien || !assets.bullet || !assets.cube) {
    return;
  }

  std::vector<Light> sceneLights = lights;

  for (const auto &bullet : std::views::reverse(bullets)) {
    auto &light = sceneLights.emplace_back();
    light.type = LightType::Point;
    light.position = bullet.transform.position + glm::vec3(0, 1, 0);
    light.color = bullet.fromEnemy ? glm::vec3(1, 0.1f, 0.2f) : glm::vec3(1, 0.6f, 0.1f);
    light.intensity = 8;
    light.range = bullet.fromEnemy ? 4 : 7;
  }

  ctx.renderer3D.Begin3D(camera, *assets.skybox, sceneLights);
  ctx.renderer3D.Draw(*assets.spaceship, player.transform);

  for (const auto &bunker : bunkers) {
    for (const auto &part : bunker.parts) {
      ctx.renderer3D.Draw(*assets.cube, part.transform);
    }
  }

  for (const auto &bullet : bullets) {
    ctx.renderer3D.Draw(*assets.bullet, bullet.transform, bullet.fromEnemy ? ENEMY_BULLET_COLOR : PLAYER_BULLET_COLOR);
  }

  for (const auto &col : wave.enemies) {
    for (const auto &enemy : col) {
      ctx.renderer3D.Draw(*assets.alien, enemy.transform, enemy.lives == 1 ? ENEMY_HALF_COLOR : ENEMY_FULL_COLOR);
    }
  }

  ctx.renderer3D.End3D();

  ctx.renderer.Draw(stats.scoreText);
  ctx.renderer.Draw(stats.livesText);
  ctx.renderer.Draw(stats.highScoreText);

  if (screen != Screen::Playing) {
    RenderResultScreen();
  }
}

void Game::RenderResultScreen() const {
  sf::RectangleShape backdrop(gConfig.windowSize);
  backdrop.setFillColor(SCREEN_BACKDROP_COLOR);
  ctx.renderer.Draw(backdrop);

  DrawCenteredText("GAME OVER", SCREEN_TITLE_SIZE, 0.35f, SCREEN_TITLE_COLOR);
  DrawCenteredText("Score: " + std::to_string(stats.score), SCREEN_MESSAGE_SIZE, 0.48f, SCREEN_MESSAGE_COLOR);
  DrawCenteredText("Max Score: " + std::to_string(stats.highScore), SCREEN_MESSAGE_SIZE, 0.55f, SCREEN_MESSAGE_COLOR);
  DrawCenteredText("ENTER = JUGAR DE NUEVO", SCREEN_HINT_SIZE, 0.68f, SCREEN_HINT_COLOR);
}

void Game::DrawCenteredText(const sf::String &value, unsigned int size, float yRatio, sf::Color color) const {
  sf::Text text(GetDefaultFont(), value, size);
  text.setFillColor(color);
  text.setOrigin(text.getLocalBounds().getCenter());
  text.setPosition({gConfig.windowSize.x / 2.f, gConfig.windowSize.y * yRatio});
  ctx.renderer.Draw(text);
}
