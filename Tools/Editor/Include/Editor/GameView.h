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

  // El motor alojado, visto desde el marco: una interfaz para que enlazar el editor no exija un registro de escenas.
  class GameView {
  public:
    virtual ~GameView() = default;

    // Un frame, en este orden: BeginFrame antes de construir la interfaz que muestra la textura; Update y Compose, después.
    virtual void BeginFrame(std::span<const sf::Event> events) = 0; // los eventos del juego y la superficie del frame anterior
    virtual void Update() = 0;
    virtual void Compose() = 0;

    virtual const sf::RenderTexture &Texture() const = 0; // el último frame compuesto: el juego y su GUI, sin cursor
    // La imagen en su panel, medida en este frame en el área cliente de la principal; el motor la usa desde el siguiente.
    virtual void SetSurface(const PresentationSurface &surface) = 0;
    virtual std::optional<PresentationSurface> Surface() const = 0; // la de este frame; vacía hasta el primer dibujo del panel

    virtual void SetGameFocus(bool focus) = 0; // el que decide GameInput
    virtual void SetAppFocus(bool focus) = 0; // alguna ventana del editor está en primer plano
    virtual void SetPauseWithoutGameFocus(bool pause) = 0; // preferencia: sin foco de juego también se para el reloj

    virtual PlaybackState Playback() const = 0;
    virtual void Play() = 0;
    virtual void Pause() = 0;
    virtual void Step() = 0; // en pausa, un solo Update con delta fijo en el siguiente frame
    virtual void Stop() = 0; // cambio ordinario al menú; nada avanza hasta jugar

    virtual std::string Scene() const = 0; // escena activa
    virtual bool ChangeScene(const std::string &name) = 0; // false si no existe o ya hay un cambio pendiente
    virtual bool CursorHidden() const = 0; // la escena oculta su cursor o captura el ratón: dentro de la vista no se ve ninguno
    virtual bool MouseConfined() const = 0; // el motor pide encerrar el ratón (escena, foco y pausa): el editor lo hace en la vista
    virtual bool PauseMenuOpen() const = 0; // la pausa del propio juego (Esc)
    virtual bool TakeMaximizeRequest() = 0; // el juego pidió Alt+Enter: el editor maximiza o restaura la vista; true una vez
    virtual EngineContext &Context() = 0; // los gestores del motor, con la API pública de las escenas: los paneles
    virtual ::Scene *FindScene(const std::string &name) = 0; // una escena registrada, sin quedársela; nullptr si no existe
  };

  // Crea la vista con el motor y las escenas que enlace el ejecutable, arrancando en firstScene.
  using GameViewFactory = std::function<std::unique_ptr<GameView>(EditorApp &app, const std::string &firstScene)>;
  std::unique_ptr<GameView> MakeEngineGameView(EditorApp &app, const std::string &firstScene); // GameSession.cpp
} // namespace AeEditor
