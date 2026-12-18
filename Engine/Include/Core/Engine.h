#pragma once

#include "Core/DisplayPrompt.h"
#include "Core/DisplaySettings.h"
#include "Core/EngineContext.h"
#include "Core/EngineHost.h"
#include "Core/EngineVisitor.h"
#include "Core/Overlay.h"
#include "Scene/SceneFactory.h"
#include <SFML/Graphics.hpp>
#include <memory>
#include <optional>
#include <span>

class Engine {
private:
  EngineHost defaultHost_; // anfitrión del juego independiente
  EngineHost *host_; // anfitrión que decide ventana, superficie y foco
  std::unique_ptr<sf::RenderWindow> ownWindow_; // ventana propia si el anfitrión no da una
  sf::RenderWindow &window_; // la propia o la del anfitrión
  const PresentTarget target_; // dónde se compone el juego
  sf::RenderTexture surface_; // juego, GUI y cursor compuestos
  EngineContext context_;

  SceneFactory::Scenes scenes_;
  Scene *currentScene_;

  Overlay overlay_;
  DisplayPrompt displayPrompt_; // pregunta si se mantiene un cambio de pantalla
  DisplayConfirmation displayConfirmation_; // plazo en reloj real para responder esa pregunta
  bool cursorWasVisible_;
  bool promptCursorWasVisible_ = true; // visibilidad del cursor antes de abrir la pregunta de pantalla
  bool scenePaused_ = false;
  Playback playback_; // jugar, pausar, avanzar o detener

  DisplayMode display_; // modo aplicado a la ventana propia
  bool windowedMaximized_ = false; // maximizada la última vez en ventana
  bool windowedBorderless_ = false; // sin bordes la última vez en ventana
  bool persistDisplaySizes_ = false; // guarda los tamaños junto con el modo
  VideoSettings video_; // sincronización vertical y límite de FPS
  std::uint64_t savedGamepadRevision_ = 0; // revisión de las preferencias del mando guardadas

public:
  explicit Engine(EngineHost *host = nullptr); // sin anfitrión, el juego independiente de siempre

  bool IsRunning() const;
  bool HasFocus() const; // foco de juego, decidido por el anfitrión

  void ProcessEvent(); // entrega al juego los eventos de la ventana
  void ProcessEvents(std::span<const sf::Event> events); // entrega al juego solo sus eventos
  void Update();
  void Render(); // compone el juego y presenta la ventana
  void Compose(); // dibuja el juego sin presentarlo
  void Present();
  void SyncSurface(); // aplica la superficie del anfitrión

  const sf::RenderTexture &SurfaceTexture() const { return surface_; } // último frame compuesto
  EngineContext &Context() { return context_; } // los gestores, como los ven las escenas
  const EngineContext &Context() const { return context_; }
  Scene *FindScene(std::string_view name); // escena registrada con ese nombre, o nullptr
  bool IsPauseMenuOpen() const;

  void Play();
  void Pause();
  void Stop(); // vuelve al menú y espera a que se pida jugar
  void Step(); // avanza un Update en pausa
  PlaybackState GetPlayback() const { return playback_.State(); }

private:
  friend EngineVisitor;
  void BeginEvents();
  void DeliverEvent(const sf::Event &event);
  void DispatchEvent(const sf::Event &event);
  void EndEvents();
  void ComposeWindow();
  void ComposeTexture();
  sf::Vector2i TargetOrigin() const;
  bool GameFocus() const;
  PauseState CurrentPause() const;
  void StartFirstScene();
  std::vector<std::string> SceneNames() const; // escenas que existen, ordenadas
  std::string HomeScene() const; // a dónde se vuelve al pedir el menú
  void EventWindowClose();
  void CloseWindow(); // cierra el juego sin preguntar a la escena
  void EventWindowResized(sf::Vector2u size);
  void EventWindowFocusLost();
  void EventWindowFocusGained();
  void ApplyPause(PauseState pause);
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
  void EventDisplayRequest(const WindowRequest &request); // una escena pidió otro modo por el servicio de ventana
  void SetWindowCapabilities(); // qué tamaños ofrece el sistema a la ventana propia
  void RefreshDisplay(); // actualiza el estado de la ventana
  void SaveDisplayMode(); // guarda el modo aplicado como confirmado
  void ApplyVideoSettings(const VideoSettings &settings); // aplica el vídeo a la ventana sin guardarlo
  void ApplySavedVideoSettings(); // los que eligió el jugador en una sesión anterior
  void EventVideoRequest(const VideoSettings &settings); // aplica y guarda el vídeo que pide una escena
  void ApplySavedGamepadPreferences(); // el mando, como lo guardó el jugador
  void SaveGamepadPreferences(); // lo guarda cuando una escena lo cambia
  void UpdateDisplayConfirmation();
  void SetDisplayPromptVisible(bool visible);
  void SyncDisplayPrompt(); // muestra la pregunta del cambio de pantalla
  void RegisterScenes();
  bool IsModalOpen() const;
};
