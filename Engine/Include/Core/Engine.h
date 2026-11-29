#pragma once

#include "Core/DisplayPrompt.h"
#include "Core/DisplaySettings.h"
#include "Core/EngineContext.h"
#include "Core/EngineVisitor.h"
#include "Core/Overlay.h"
#include "Scene/SceneFactory.h"
#include <SFML/Graphics.hpp>
#include <optional>

class Engine {
private:
  sf::RenderWindow window_;
  EngineContext context_;

  SceneFactory::Scenes scenes_;
  Scene *currentScene_;

  Overlay overlay_;
  DisplayPrompt displayPrompt_; // pregunta si se mantiene un cambio de pantalla
  DisplayConfirmation displayConfirmation_; // plazo en reloj real para responder esa pregunta
  bool cursorWasVisible_;
  bool promptCursorWasVisible_ = true; // visibilidad del cursor antes de abrir la pregunta de pantalla
  bool scenePaused_ = false;

  bool fullscreen_ = false; // Estado actual: ventana normal o pantalla completa
  std::optional<sf::Vector2u> lastWindowedSize_; // Tamaño de la ventana antes de ir a pantalla completa

public:
  Engine();

  bool IsRunning() const;
  bool HasFocus() const;

  void ProcessEvent();
  void Update();
  void Render();

private:
  friend EngineVisitor;
  void EventWindowClose();
  void EventWindowResized(sf::Vector2u size);
  void EventWindowFocusLost();
  void EventWindowFocusGained();
  void SetScenePaused(bool paused);
  void SyncScenePause();
  void EventGamepadConnected(int id);
  void EventGamepadDisconnected(int id);
  void EventWindowScreenshot() const;
  void EventSceneChange(const std::string &name);
  void EventSceneRestart();
  void EventSceneMenuReturn();
  void EventOverlayPauseToggle();
  void EventOverlaySelect(OverlaySelection selection);
  void EventFullscreenToggle();
  void EventDisplayConfirm();
  void EventDisplayCancel();
  void ApplyWindowSettings();
  void ApplyDisplayMode(DisplayMode mode);
  void ApplySavedDisplayMode();
  void UpdateDisplayConfirmation();
  void SetDisplayPromptVisible(bool visible);
  void RegisterScenes();
  bool IsModalOpen() const;
};
