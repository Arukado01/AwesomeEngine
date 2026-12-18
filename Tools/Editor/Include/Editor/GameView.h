#pragma once

#include "Core/EngineHost.h"
#include "Graphics/PresentationSurface.h"

#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Window/Event.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>

struct EngineContext;
class Scene;

// El juego dentro del editor de una raíz.
namespace AeEditor {
  class EditorApp;

  // Motor alojado tras una interfaz, sin registro de escenas.
  class GameView {
  public:
    virtual ~GameView() = default;

    // BeginFrame va antes de la interfaz, Update y Compose después.
    virtual void BeginFrame(std::span<const sf::Event> events) = 0; // los eventos del juego y la superficie del frame anterior
    virtual void Update() = 0;
    virtual void Compose() = 0;

    virtual const sf::RenderTexture &Texture() const = 0; // último frame con juego y GUI, sin cursor
    // Superficie medida en este frame, el motor la usa después.
    virtual void SetSurface(const PresentationSurface &surface) = 0;
    virtual std::optional<PresentationSurface> Surface() const = 0; // la de este frame, vacía antes del primer dibujo

    virtual void SetGameFocus(bool focus) = 0; // el que decide GameInput
    virtual void SetAppFocus(bool focus) = 0; // alguna ventana del editor está en primer plano
    virtual void SetPauseWithoutGameFocus(bool pause) = 0; // sin foco de juego también para el reloj

    virtual PlaybackState Playback() const = 0;
    virtual void Play() = 0;
    virtual void Pause() = 0;
    virtual void Step() = 0; // avanza un Update en pausa
    virtual void Stop() = 0; // vuelve al menú y nada avanza hasta jugar

    virtual std::string Scene() const = 0; // escena activa
    virtual bool ChangeScene(const std::string &name) = 0; // false si no existe o ya hay un cambio pendiente
    virtual bool CursorHidden() const = 0; // la escena oculta el cursor dentro de la vista
    virtual bool MouseConfined() const = 0; // el motor pide encerrar el ratón en la vista
    virtual bool PauseMenuOpen() const = 0; // la pausa del propio juego (Esc)
    virtual bool TakeMaximizeRequest() = 0; // Alt+Enter del juego, true una vez para maximizar
    virtual EngineContext &Context() = 0; // gestores del motor para los paneles
    virtual ::Scene *FindScene(const std::string &name) = 0; // escena registrada sin quedársela, nullptr si no existe
  };

  // Crea la vista con las escenas enlazadas, desde firstScene.
  using GameViewFactory = std::function<std::unique_ptr<GameView>(EditorApp &app, const std::string &firstScene)>;
  std::unique_ptr<GameView> MakeEngineGameView(EditorApp &app, const std::string &firstScene); // GameSession.cpp
} // namespace AeEditor
