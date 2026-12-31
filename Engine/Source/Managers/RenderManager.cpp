// Copyright (c) 2026 Carlos Cortina

#include "Managers/RenderManager.h"

#include <utility>

#include "Graphics/Effects/EffectBloom.h"
#include "Graphics/Effects/EffectMonitor.h"
#include "Graphics/Effects/EffectGlitch.h"

#include "Core/EngineConfig.h"
#include "Utils/Verify.h"

RenderManager::RenderManager()
    : target_(sf::Vector2u(gConfig.windowSize), {24, 8, 4, 4, 6}),
      backgroundTexture_("Content/Textures/Background.png"),
      background_(gConfig.windowSize) {
  target_.setSmooth(true);

  background_.setTexture(&backgroundTexture_);
  background_.setFillColor(gConfig.backgroundColor);

  if (sf::Shader::isAvailable()) {
    VERIFY(effectsTarget_.resize(sf::Vector2u(gConfig.windowSize)));

    // Post Process Effects
    effects_.emplace_back(std::make_unique<EffectBloom>());
    effects_.emplace_back(std::make_unique<EffectMonitor>());
    // effects_.emplace_back(std::make_unique<EffectGlitch>());
  }
}

void RenderManager::Draw(const sf::Drawable &drawable) {
  target_.draw(drawable);
}

void RenderManager::SetView(const sf::View &view) { target_.setView(view); }

void RenderManager::ResetView() { SetView(target_.getDefaultView()); }

void RenderManager::SetBloom(bool enabled) { bloom_ = enabled; }

void RenderManager::BeginDrawing() {
  target_.clear();
  Draw(background_);
}

const sf::Texture &RenderManager::FinishDrawing() {
  target_.display();

  sf::RenderTexture *input = &target_;
  sf::RenderTexture *output = &effectsTarget_;

  for (auto &effect : effects_) {
    // Si la escena apagó el Bloom, se lo salta
    if (!bloom_ && dynamic_cast<EffectBloom *>(effect.get())) {
      continue;
    }

    output->clear();
    effect->Apply(input->getTexture(), *output);
    output->display();

    std::swap(input, output);
  }

  return input->getTexture();
}
