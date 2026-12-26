// Copyright (c) 2026 Carlos Cortina

#pragma once

#include "Config/RunnerConfig.h"

#include <SFML/Audio/Music.hpp>
#include <SFML/Audio/Sound.hpp>
#include <deque>
#include <optional>

namespace Runner {
  class Game : public Scene {
  private:
    Player player;
    std::deque<Obstacle> obstacles;
    Stats stats;
    GameOverState gameOver;
    std::shared_ptr<sf::Music> music;
    std::array<std::shared_ptr<sf::Sound>, static_cast<std::size_t>(PlayerSound::Count)> soundEffects;
    AudioGroup audioGroup;
    sf::RectangleShape ground;
    std::array<BackgroundLayer, BACKGROUND_LAYER_COUNT> backgroundLayers;
    BackgroundLayer foregroundCity;
    sf::RectangleShape platformFront;
    float platformOffset = 0;
    sf::Texture *obstacleTexture = nullptr;

  public:
    explicit Game(EngineContext &);

    void Start() override;
    void Update() override;
    void Render() const override;
    void OnPause(bool paused) override;
    void OnCleanup() override;

  private:
    void InitEnvironment();
    void InitGameOver();

    void BindInputs();

    void StartPlayer();
    void StartStats();

    void UpdatePlayer();
    void UpdatePlayerSize();
    bool CanPlayerStand() const;
    void SetSlidePhase(SlidePhase phase);
    void UpdatePlayerGrounded();
    void UpdatePlayerAnimation(bool emitSound = true);
    void UpdatePlayerEffects();
    void UpdateEffects();
    void UpdateEnvironment(float deltaTime);
    void UpdateObstacles();
    void UpdateStats();
    int GetDistance() const;
    void UpdateGameOver();

    void EventPlayerFootstep(int contactFrame, bool emitSound = true);
    void PlayPlayerSound(PlayerSound sound);
    void StopPlayerSounds();
    void EmitDust(sf::Vector2f position, int count, bool sliding);
    void EventObstacleSpawn();
    void EventGameOver();

    void HandleCollisionsPlayerObstacles();

    static sf::Texture &LoadTexture(EngineContext &context, const std::string &filename, bool repeated = false);
    std::optional<ObstacleHit> SweepObstacle(const sf::FloatRect &previousPlayer, const sf::FloatRect &currentPlayer,
                                             const sf::FloatRect &previousObstacle, const sf::FloatRect &currentObstacle) const;
    static bool OverlapsHorizontally(const sf::FloatRect &playerBounds, const sf::FloatRect &obstacleBounds);
    void RenderGameOver() const;
    void RenderEnvironment() const;
    void RenderObstacle(const Obstacle &obstacle) const;
  };
} // namespace Runner
