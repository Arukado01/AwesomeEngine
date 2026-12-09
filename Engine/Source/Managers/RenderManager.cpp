#include "Managers/RenderManager.h"

#include <utility>

#include "Graphics/Effects/EffectBloom.h"
#include "Graphics/Effects/EffectMonitor.h"
#include "Graphics/Effects/EffectGlitch.h"

#include "Core/EngineConfig.h"
#include "Graphics/ViewFit.h"
#include "Utils/Verify.h"

RenderManager::RenderManager()
    : target_(sf::Vector2u(gConfig.windowSize)),
      backgroundTexture_("Content/Textures/Background.png"),
      background_(gConfig.windowSize) {
  target_.setSmooth(policy_.smooth);
  backgroundTexture_.setSmooth(true); // El fondo se escala a la ventana completa: evita pixelado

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

// El cálculo vive en ViewFit para probarlo sin ventana; aquí se aplica la escala que pidió la escena.
sf::View RenderManager::GetFitView(sf::Vector2u windowSize) const {
  return FitDesignView(gConfig.windowSize, windowSize, policy_.integerScale, policy_.extend);
}

sf::View RenderManager::GetPresentationView(sf::Vector2u windowSize) const {
  if (!surface_) {
    return GetFitView(windowSize); // toda la ventana: el encaje de siempre, sin pasar por otra cuenta
  }
  return PlaceInWindow(GetFitView(surface_->size), *surface_, windowSize);
}

// La interfaz del motor solo se extiende si la escena lo pide: sus diálogos centran su contenido, del tamaño de diseño, en lo que mida.
sf::View RenderManager::GetInterfaceFitView(sf::Vector2u windowSize) const {
  return FitInterfaceView(gConfig.windowSize, windowSize, policy_.integerScale, policy_.extend, policy_.extendInterface);
}

sf::View RenderManager::GetInterfacePresentationView(sf::Vector2u windowSize) const {
  if (!surface_) {
    return GetInterfaceFitView(windowSize);
  }
  return PlaceInWindow(GetInterfaceFitView(surface_->size), *surface_, windowSize);
}

sf::Vector2u RenderManager::GetSurfaceSize() const { return target_.getSize(); }

sf::Vector2f RenderManager::GetDesignSize() const { return GetFitView(target_.getSize()).getSize(); }

float RenderManager::GetDesignScale() const { return DesignScale(GetFitView(target_.getSize()), target_.getSize()); }

void RenderManager::SetSurface(const std::optional<PresentationSurface> &surface) { surface_ = surface; }

void RenderManager::SetPolicy(const RenderPolicy &policy) {
  policy_ = policy;
  // Solo cambia el filtro del frame compuesto: las texturas compartidas de la caché no se tocan.
  target_.setSmooth(policy_.smooth);
}

void RenderManager::ResetPolicy() { SetPolicy(RenderPolicy{}); }

void RenderManager::BeginDrawing() {
  target_.clear();
  target_.setView(target_.getDefaultView()); // El fondo se dibuja en coords de ventana: cubre todo el sobrante
  Draw(background_);

  SetView(GetFitView(target_.getSize())); // El contenido de diseño se encaja dentro sin deformar
}

/* Ajusta el render al tamaño de la ventana. El sobrante del aspecto se rellena
   con el fondo (nunca con franjas negras) y el contenido se dibuja encima. */
void RenderManager::Resize(sf::Vector2u size) {
  if (size == target_.getSize() || size.x == 0 || size.y == 0) {
    return; // Mismo tamaño o ventana minimizada: nada que hacer
  }

  VERIFY(target_.resize(size));
  target_.setSmooth(policy_.smooth); // resize() restablece el filtro: se reaplica el que pidió la escena

  if (!effects_.empty()) { // Los efectos post-proceso comparten el tamaño del render
    VERIFY(effectsTarget_.resize(size));
  }

  background_.setSize(sf::Vector2f(size)); // El fondo estira su textura a la ventana completa
}

const sf::Texture &RenderManager::FinishDrawing() {
  target_.display();

  if (!policy_.effects) {
    return target_.getTexture(); // La escena pidió el frame sin posproceso
  }

  sf::RenderTexture *input = &target_;
  sf::RenderTexture *output = &effectsTarget_;

  for (auto &effect : effects_) {
    output->clear();
    // Cada pase dibuja la textura completa 1:1: sin la vista por defecto, el
    // pase heredaría la vista letterbox de la escena y ampliaría el frame.
    output->setView(output->getDefaultView());
    effect->Apply(input->getTexture(), *output);
    output->display();

    std::swap(input, output);
  }

  return input->getTexture();
}
