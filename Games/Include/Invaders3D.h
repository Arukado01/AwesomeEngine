// Copyright (c) 2026 Carlos Cortina

#pragma once

#include "Types/Invaders3DTypes.h"

namespace Invaders3D {
  class Game : public Scene {
  private:
    Player player;
    Camera camera;
    Wave wave;
    std::vector<Bunker> bunkers;
    std::vector<Bullet> bullets;
    std::vector<Light> lights;
    Stats stats;
    Assets assets;
    Screen screen = Screen::Playing;
    sf::Sound laserSound;
    sf::Sound enemyLaserSound;
    sf::Sound explosionSound;

  public:
    Game(EngineContext &);

    void Start();
    void OnEvent(const sf::Event &);
    void Update();
    void Render() const;

  private:
    void InitAssets();
    void InitPlayer();
    void InitWave();
    void InitStats();
    void InitSounds();

    void BindInputs();

    void StartPlayer();
    void StartCamera();
    void StartWave();
    void StartBunkers();
    void StartBunker(Bunker &bunker, int i);
    void StartLights();
    void StartStats();

    void UpdatePlayer();
    void UpdateBullets();
    void UpdateWave();

    void EventPlayerShoot();
    void EventPlayerHit();
    void EventEnemyShoot();
    void EventEnemyDead();
    void EventGameEnd();

    void HandleCollisions();
    void HandleCollisionsEnemiesBunker();
    void HandleCollisionsBullets();
    void HandleCollisionsBulletPlayer(Bullet &bullet);
    void HandleCollisionsBulletEnemies(Bullet &bullet);
    void HandleCollisionsBulletBunkers(Bullet &bullet);

    void RenderResultScreen() const;
    void DrawCenteredText(const sf::String &value, unsigned int size, float yRatio, sf::Color color) const;
  };
} // namespace Invaders3D
