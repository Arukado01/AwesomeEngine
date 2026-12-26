// Copyright (c) 2026 Carlos Cortina

#pragma once

#include "Types/SpaceInvadersTypes.h"

#include <memory>

namespace SpaceInvaders {
  class Game : public Scene {
  private:
    Player player;
    Wave wave;
    std::vector<Bunker> bunkers;
    std::vector<Bullet> bullets;
    Screen screen = Screen::Playing;

    AudioGroup audioGroup;
    std::shared_ptr<sf::Music> music;
    std::shared_ptr<sf::Sound> shootSound;

  public:
    Game(EngineContext &);

    void Start();
    void OnEvent(const sf::Event &);
    void Update();
    void Render() const;
    void OnPause(bool);
    void OnCleanup();

  private:
    void InitPlayer();
    void InitWave();
    void InitAudio();

    void BindInputs();

    void StartPlayer();
    void StartWave();
    void StartEnemy(Enemy &enemy, int i, int j);
    void StartBunkers();
    void StartBunker(Bunker &bunker, int i);
    void StartBunkerPart(BunkerPart &part, sf::FloatRect bounds);

    void UpdatePlayer();
    void UpdateBullets();

    void EventPlayerShoot();
    void EventEnemiesMovement();
    void EventEnemyShoot();
    void EventEnemyDead();
    void EventGameEnd(Screen result);

    void HandleCollisions();
    void HandleCollisionsEnemiesMap();
    void HandleCollisionsEnemiesBunker();
    void HandleCollisionsBullets();
    void HandleCollisionsBulletPlayer(Bullet &bullet);
    void HandleCollisionsBulletEnemies(Bullet &bullet);
    void ResolveCollisionBulletEnemy(Bullet &bullet, Enemy &enemy);
    void HandleCollisionsBulletBunkers(Bullet &bullet);
    void ResolveCollisionBulletBunker(Bullet &bullet, Bunker &bunker);
    void ResolveCollisionBulletBunkerPart(Bullet &bullet, BunkerPart &part);

    void RenderResultScreen() const;
    void DrawCenteredText(const sf::String &value, unsigned int size, float yRatio, sf::Color color) const;
  };
} // namespace SpaceInvaders
