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
  EngineHost defaultHost_; // sin anfitrión: el juego independiente de siempre
  EngineHost *host_; // decide ventana, superficie, foco de juego y qué hacer con el cierre y la pantalla completa
  std::unique_ptr<sf::RenderWindow> ownWindow_; // la ventana del motor cuando el anfitrión no aporta la suya
  sf::RenderWindow &window_; // la propia o la del anfitrión
  const PresentTarget target_; // dónde se compone el juego; no cambia durante la vida del motor
  sf::RenderTexture surface_; // destino Texture: juego, GUI y cursor compuestos; vive más que la GUI que dibuja en ella
  EngineContext context_;

  SceneFactory::Scenes scenes_;
  Scene *currentScene_;

  Overlay overlay_;
  DisplayPrompt displayPrompt_; // pregunta si se mantiene un cambio de pantalla
  DisplayConfirmation displayConfirmation_; // plazo en reloj real para responder esa pregunta
  bool cursorWasVisible_;
  bool promptCursorWasVisible_ = true; // visibilidad del cursor antes de abrir la pregunta de pantalla
  bool scenePaused_ = false;
  Playback playback_; // jugar, pausar, avanzar un paso o detener, a petición del anfitrión

  DisplayMode display_; // Lo aplicado a la ventana propia: pantalla completa o no, el tamaño que tiene (o tenía) en ventana, la resolución pedida para la pantalla completa, si está maximizada y si va sin bordes
  bool windowedMaximized_ = false; // La ventana estaba maximizada la última vez que no estuvo en pantalla completa
  bool windowedBorderless_ = false; // La ventana iba sin bordes la última vez que no estuvo en pantalla completa
  bool persistDisplaySizes_ = false; // Una escena pidió tamaños por el servicio de ventana, o ya venían guardados: se guardan con el modo
  VideoSettings video_; // La sincronización vertical y el límite de FPS de la ventana propia
  std::uint64_t savedGamepadRevision_ = 0; // Revisión de las preferencias del mando que ya está en Save.json

public:
  explicit Engine(EngineHost *host = nullptr); // sin anfitrión, el juego independiente de siempre

  bool IsRunning() const;
  bool HasFocus() const; // foco de juego: lo decide el anfitrión; por defecto es el de la ventana

  void ProcessEvent(); // lee la cola de la ventana y entrega cada evento al juego
  void ProcessEvents(std::span<const sf::Event> events); // el anfitrión lee la cola y entrega solo lo que va al juego
  void Update();
  void Render(); // compone el juego y presenta la ventana
  void Compose(); // dibuja el juego en su destino sin presentar: el anfitrión dibuja lo suyo después
  void Present();
  void SyncSurface(); // aplica la superficie del anfitrión; llamarlo antes de construir una interfaz que muestre la textura

  const sf::RenderTexture &SurfaceTexture() const { return surface_; } // destino Texture: el último frame compuesto
  EngineContext &Context() { return context_; } // los gestores, con la misma API pública que usan las escenas
  const EngineContext &Context() const { return context_; }
  Scene *FindScene(std::string_view name); // la escena registrada con ese nombre, para el anfitrión (editor de niveles); nullptr si no existe
  bool IsPauseMenuOpen() const;

  void Play();
  void Pause();
  void Stop(); // vuelve al menú con el cambio de escena ordinario y nada avanza hasta que se pida jugar
  void Step(); // en pausa, un solo Update con delta fijo en el siguiente frame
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
  void RefreshDisplay(); // pone al día lo que se sabe de la ventana y se lo cuenta al servicio de ventana
  void SaveDisplayMode(); // guarda el modo aplicado como confirmado
  void ApplyVideoSettings(const VideoSettings &settings); // pone a la ventana propia la sincronización vertical y el límite de FPS; no los guarda
  void ApplySavedVideoSettings(); // los que eligió el jugador en una sesión anterior
  void EventVideoRequest(const VideoSettings &settings); // una escena eligió otros: se aplican al momento y se guardan
  void ApplySavedGamepadPreferences(); // el mando, como lo guardó el jugador
  void SaveGamepadPreferences(); // lo guarda cuando una escena lo cambia
  void UpdateDisplayConfirmation();
  void SetDisplayPromptVisible(bool visible);
  void SyncDisplayPrompt(); // quién pregunta por un cambio a prueba, el motor o la escena, y lo que le queda
  void RegisterScenes();
  bool IsModalOpen() const;
};
