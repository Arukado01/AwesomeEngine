// Copyright (c) 2026 Carlos Cortina

#pragma once

#include "Types/ClickerTypes.h"

namespace Clicker {
  class Game : public Scene {
  private:
    Target target;
    Stats stats;

  public:
    Game(EngineContext &);

    void Start();
    void Update();
    void Render() const;

  private:
    void InitTarget();
    void InitStats();

    void StartInputs();

    void StartTarget();
    void StartStats();

    void UpdateStats();
    void UpdateTarget();
    void UpdateTargetColor();

    void EventTargetClicked();
    void EventTargetTeleport();
    void EventStatsScoreIncrease();

    bool IsTargetHovered() const;
  };
} // namespace Clicker
