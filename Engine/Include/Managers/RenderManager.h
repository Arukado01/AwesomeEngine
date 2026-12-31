// Copyright (c) 2026 Carlos Cortina

#pragma once
#include <SFML/Graphics.hpp>

#include <vector>
#include <memory>

#include "Graphics/Effect.h"

class RenderManager {
private:
  sf::RenderTexture target_;
  sf::Texture backgroundTexture_;
  sf::RectangleShape background_;

  std::vector<std::unique_ptr<Effect>> effects_;
  sf::RenderTexture effectsTarget_;
  bool bloom_ = true;

public:
  RenderManager();
  void Draw(const sf::Drawable &drawable);

  void SetView(const sf::View &view);
  void ResetView();
  void SetBloom(bool enabled); // Las escenas 3D lo apagan en Start

private:
  friend class Engine;

  void BeginDrawing();
  const sf::Texture &FinishDrawing();
};
