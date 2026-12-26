// Copyright (c) 2026 Carlos Cortina

#pragma once

#include "Types/FlappyBirdTypes.h"

#include <memory>

namespace FlappyBird {
  class Game : public Scene {
  private:
    Generation generation;
    std::vector<Obstacle> obstacles;
    sf::Clock clock;
    std::array<BackgroundLayer, BACKGROUND_LAYER_COUNT> backgroundLayers;

    Mode mode = Mode::AI;
    Screen screen = Screen::Menu;
    MenuButton playerButton;
    MenuButton aiButton;
    Cooldown gameOverCooldown;

    AudioGroup audioGroup;
    std::shared_ptr<sf::Music> music;
    std::shared_ptr<sf::Sound> jumpSound;

  public:
    Game(EngineContext &);

    void Start();
    void OnEvent(const sf::Event &);
    void Update();
    void Render() const;
    void OnPause(bool);
    void OnCleanup();

  private:
    void InitGeneration();
    void InitBirds();
    void InitBird(Bird &bird);
    void InitStats();
    void InitBackground();
    void InitAudio();
    void InitMenu();
    void InitMenuButton(MenuButton &button, const sf::String &text, float yRatio);

    void StartMatch(Mode selected);
    void StartGeneration();
    void StartStats();
    void StartBirds();
    void StartBird(Bird &bird);

    void UpdateMenu();
    void UpdateBackground(float deltaTime);
    void UpdateGeneration();
    void UpdateBird(Bird &bird);
    void UpdateBirdTargetObstacle(Bird &bird);
    void UpdateBirdMove(Bird &bird);
    void UpdateBirdRotation(Bird &bird);
    void UpdateObstacles();
    void UpdateObstacle(Obstacle &obstacle);

    void EventBirdJump(Bird &bird);
    void EventGameOver();
    void EventRestartBird(Bird &bird);
    void EventObstacleSpawn();
    void EventGenerationNext();
    void EventGenerationNextStats();

    void HandleCollisions();
    void HandleCollisionsBirds();
    void ResolveCollisionBird(Bird &bird);
    void HandleCollisionsObstacle();
    void ResolveCollisionObstacle();

    void RenderMenu() const;
    void RenderGameOver() const;
    void DrawCenteredText(const sf::String &value, unsigned int size, float yRatio) const;

    std::optional<Mode> FindModeHovered() const;
    float GetSigmoid(float value) const;
    bool ShouldBirdJump(const Bird &bird) const;
    bool ShouldBirdDie(const Bird &bird) const;
    bool ShouldObstacleSpawn() const;
  };
} // namespace FlappyBird