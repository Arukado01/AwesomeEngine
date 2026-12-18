#include "Editor/GameView.h"

#include "Core/Engine.h"
#include "Editor/EditorApp.h"

#include <utility>

namespace AeEditor {
  namespace {
    // Anfitrión del editor: su ventana, destino textura, foco de juego propio y sin cursor del motor.
    class EditorHost final : public EngineHost {
    public:
      sf::RenderWindow *window = nullptr;
      std::string firstScene;
      std::optional<PresentationSurface> surface; // la de este frame; vacía hasta el primer dibujo: toda la ventana
      bool gameFocus = false;
      bool appFocus = true;
      bool pauseWithoutGameFocus = false;
      bool closeRequested = false;
      bool maximizeRequested = false;
      bool mouseConfined = false; // el motor pide encerrar el ratón; el editor lo encierra en la imagen de la vista

      sf::RenderWindow *Window() override { return window; }
      std::string FirstScene() const override { return firstScene; }
      PresentTarget Target() const override { return PresentTarget::Texture; }
      std::optional<PresentationSurface> Surface(sf::Vector2u) const override { return surface; }
      bool GameHasFocus(bool) const override { return gameFocus && appFocus; } // el foco de la ventana no cuenta
      // Sin el foco del sistema se para, como el juego independiente; sin foco de juego, solo si lo pide la preferencia.
      bool PauseWithoutFocus() const override { return !appFocus || pauseWithoutGameFocus; }
      bool DrawEngineCursor() const override { return false; }
      void OnCloseRequest() override { closeRequested = true; } // «Quit» de la pausa del juego: dentro del editor es Detener
      void OnDisplayModeRequest() override { maximizeRequested = true; } // Alt+Enter: maximizar la vista sin recrear la ventana
      // En la ventana del editor encerraría el ratón en toda ella, aunque la vista esté en otro panel o en otra ventana.
      bool ConfineMouse(bool confine) override {
        mouseConfined = confine;
        return true;
      }
    };

    class GameSession final : public GameView {
    private:
      EditorHost host_;
      std::unique_ptr<Engine> engine_;
      // Lo que midió el panel; llega al motor en el frame siguiente, porque Compose rehace la textura si la superficie cambia.
      std::optional<PresentationSurface> measured_;

    public:
      GameSession(EditorApp &app, const std::string &firstScene) {
        host_.window = &app.Window();
        host_.firstScene = firstScene;
        engine_ = std::make_unique<Engine>(&host_);
      }

      void BeginFrame(std::span<const sf::Event> events) override {
        if (measured_) {
          host_.surface = measured_; // la del frame anterior: con ella se trasladan los eventos de este y se compone
        }
        engine_->ProcessEvents(events);
        if (std::exchange(host_.closeRequested, false)) {
          engine_->Stop(); // ya fuera del reparto de eventos: el motor no cambia de escena a mitad de sí mismo
        }
      }
      void Update() override { engine_->Update(); }
      void Compose() override { engine_->Compose(); }

      const sf::RenderTexture &Texture() const override { return engine_->SurfaceTexture(); }
      void SetSurface(const PresentationSurface &surface) override { measured_ = surface; }
      std::optional<PresentationSurface> Surface() const override { return host_.surface; }

      void SetGameFocus(bool focus) override { host_.gameFocus = focus; }
      void SetAppFocus(bool focus) override { host_.appFocus = focus; }
      void SetPauseWithoutGameFocus(bool pause) override { host_.pauseWithoutGameFocus = pause; }

      PlaybackState Playback() const override { return engine_->GetPlayback(); }
      void Play() override { engine_->Play(); }
      void Pause() override { engine_->Pause(); }
      void Step() override { engine_->Step(); }
      void Stop() override { engine_->Stop(); }

      std::string Scene() const override { return engine_->Context().scenes.CurrentScene(); }
      bool ChangeScene(const std::string &name) override { return engine_->Context().scenes.ChangeScene(name); }
      bool CursorHidden() const override {
        // Con la pausa del juego abierta el motor enseña el cursor y suelta la captura: ahí siempre se ve.
        const CursorManager &cursor = engine_->Context().cursor;
        return !cursor.IsVisible() || (cursor.IsCaptured() && !engine_->IsPauseMenuOpen());
      }
      bool MouseConfined() const override { return host_.mouseConfined; }
      bool PauseMenuOpen() const override { return engine_->IsPauseMenuOpen(); }
      bool TakeMaximizeRequest() override { return std::exchange(host_.maximizeRequested, false); }
      EngineContext &Context() override { return engine_->Context(); }
      ::Scene *FindScene(const std::string &name) override { return engine_->FindScene(name); } // Scene() es la escena activa
    };
  } // namespace

  std::unique_ptr<GameView> MakeEngineGameView(EditorApp &app, const std::string &firstScene) {
    return std::make_unique<GameSession>(app, firstScene);
  }
} // namespace AeEditor
