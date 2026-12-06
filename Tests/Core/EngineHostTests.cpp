#include "Core/EngineHost.h"
#include "TestSupport.h"

#include <initializer_list>
#include <string>
#include <vector>

namespace {
  // Pulsación de una tecla tal como la entrega SFML.
  sf::Event Press(sf::Keyboard::Scan scancode) { return sf::Event::KeyPressed{.code = sf::Keyboard::Key::Unknown, .scancode = scancode}; }

  // Suelta de una tecla tal como la entrega SFML.
  sf::Event Release(sf::Keyboard::Scan scancode) { return sf::Event::KeyReleased{.code = sf::Keyboard::Key::Unknown, .scancode = scancode}; }

  // Carácter que Windows traduce de una pulsación.
  sf::Event Text(char32_t unicode) { return sf::Event::TextEntered{unicode}; }

  // Anfitrión de editor: ventana ajena, textura, foco propio y sin pausar el reloj sin foco.
  class EditorHost final : public EngineHost {
  public:
    bool focus = false;
    int closeRequests = 0;
    int displayRequests = 0;
    std::optional<bool> confined; // lo último que pidió el motor: encerrar el ratón o soltarlo

    std::string FirstScene() const override { return "Runner"; }
    PresentTarget Target() const override { return PresentTarget::Texture; }
    std::optional<PresentationSurface> Surface(sf::Vector2u) const override { return PresentationSurface{{300, 40}, {900, 600}}; }
    bool GameHasFocus(bool) const override { return focus; }
    bool PauseWithoutFocus() const override { return false; }
    bool DrawEngineCursor() const override { return false; }
    void OnCloseRequest() override { ++closeRequests; }
    void OnDisplayModeRequest() override { ++displayRequests; }
    bool ConfineMouse(bool confine) override {
      confined = confine;
      return true; // lo encierra él, en la imagen de su vista
    }
  };
} // namespace

int main() {
  // 1. El anfitrión por defecto es el juego independiente: ventana propia, menú, toda la ventana, foco de la ventana y cursor del motor.
  {
    EngineHost host;
    EXPECT_TRUE(host.Window() == nullptr);
    EXPECT_TRUE(host.FirstScene().empty()); // no pide ninguna: decide el proyecto
    EXPECT_TRUE(host.Target() == PresentTarget::Window);
    EXPECT_FALSE(host.Surface({1280, 720}).has_value());
    EXPECT_TRUE(host.GameHasFocus(true));
    EXPECT_FALSE(host.GameHasFocus(false));
    EXPECT_TRUE(host.PauseWithoutFocus());
    EXPECT_TRUE(host.DrawEngineCursor());
    EXPECT_FALSE(host.ConfineMouse(true)); // el ratón lo encierra la ventana del motor, como siempre (4E.4)
    EXPECT_FALSE(host.ConfineMouse(false));
  }

  // 2. Un anfitrión redefine cada costura y el motor la consulta a través de la base.
  {
    EditorHost editor;
    EngineHost &host = editor;
    EXPECT_TRUE(host.FirstScene() == "Runner");
    EXPECT_TRUE(host.Target() == PresentTarget::Texture);
    EXPECT_TRUE(host.Surface({1920, 1080}) == (PresentationSurface{{300, 40}, {900, 600}}));
    EXPECT_FALSE(host.GameHasFocus(true)); // el foco de la ventana no decide: lo declara el anfitrión
    editor.focus = true;
    EXPECT_TRUE(host.GameHasFocus(false));
    host.OnCloseRequest();
    host.OnDisplayModeRequest();
    EXPECT_TRUE(editor.closeRequests == 1 && editor.displayRequests == 1);
    EXPECT_TRUE(host.ConfineMouse(true) && editor.confined == true);
    EXPECT_TRUE(host.ConfineMouse(false) && editor.confined == false);
  }

  // Escena inicial: manda el anfitrión; si no pide ninguna, el proyecto; y una que no existe acaba en el menú.
  {
    const std::vector<std::string> scenes = {"Cover", "Menu", "Runner"};
    EXPECT_TRUE(ResolveFirstScene("", "Menu", scenes) == "Menu"); // nadie declara nada: el menú de siempre
    EXPECT_TRUE(ResolveFirstScene("", "Cover", scenes) == "Cover"); // el proyecto abre en su portada
    EXPECT_TRUE(ResolveFirstScene("Runner", "Cover", scenes) == "Runner"); // el anfitrión elige otra
    EXPECT_TRUE(ResolveFirstScene("Menu", "Cover", scenes) == "Menu"); // también puede pedir el menú a propósito
    EXPECT_TRUE(ResolveFirstScene("", "Missing", scenes) == "Menu");
    EXPECT_TRUE(ResolveFirstScene("Missing", "Cover", scenes) == "Menu");
    EXPECT_TRUE(ResolveFirstScene("", "", scenes) == "Menu");
  }

  // 3. Con los valores por defecto la pausa es la de siempre: escena y entrada se paran juntas con ventana modal o sin foco.
  for (const bool modal : {false, true}) {
    for (const bool focus : {false, true}) {
      const bool before = modal || !focus;
      EXPECT_TRUE(ResolvePause(modal, focus, PlaybackState::Playing, true) == (PauseState{before, before}));
    }
  }

  // 4. Sin pausar el reloj sin foco: la escena sigue avanzando y solo la entrada queda en neutro.
  {
    EXPECT_TRUE(ResolvePause(false, false, PlaybackState::Playing, false) == (PauseState{false, true}));
    EXPECT_TRUE(ResolvePause(false, true, PlaybackState::Playing, false) == (PauseState{false, false}));
    EXPECT_TRUE(ResolvePause(true, true, PlaybackState::Playing, false) == (PauseState{true, true}));
    EXPECT_TRUE(ResolvePause(true, false, PlaybackState::Playing, false) == (PauseState{true, true}));
  }

  // 5. En pausa o detenida la escena no avanza y la entrada queda en neutro, haya foco o no.
  for (const PlaybackState state : {PlaybackState::Paused, PlaybackState::Stopped}) {
    for (const bool focus : {false, true}) {
      for (const bool pauseWithoutFocus : {false, true}) {
        EXPECT_TRUE(ResolvePause(false, focus, state, pauseWithoutFocus) == (PauseState{true, true}));
      }
    }
  }

  // 6. La reproducción empieza jugando y sin pasos pendientes.
  {
    const Playback playback;
    EXPECT_TRUE(playback.State() == PlaybackState::Playing);
  }

  // 7. En pausa cada paso pedido vale por exactamente un Update; jugar descarta los que queden.
  {
    Playback playback;
    EXPECT_FALSE(playback.TakeStep());
    playback.Pause();
    EXPECT_TRUE(playback.State() == PlaybackState::Paused);
    EXPECT_FALSE(playback.TakeStep());
    playback.Step();
    playback.Step();
    EXPECT_TRUE(playback.State() == PlaybackState::Paused);
    EXPECT_TRUE(playback.TakeStep());
    EXPECT_TRUE(playback.TakeStep());
    EXPECT_FALSE(playback.TakeStep());
    playback.Step();
    playback.Play();
    EXPECT_TRUE(playback.State() == PlaybackState::Playing);
    EXPECT_FALSE(playback.TakeStep());
  }

  // 8. Un paso pedido mientras juega deja la reproducción en pausa con ese paso pendiente.
  {
    Playback playback;
    playback.Step();
    EXPECT_TRUE(playback.State() == PlaybackState::Paused);
    EXPECT_TRUE(playback.TakeStep());
    EXPECT_FALSE(playback.TakeStep());
  }

  // 9. Detener descarta los pasos y pausar no la saca de ahí; un paso la deja en pausa y jugar la reanuda.
  {
    Playback playback;
    playback.Pause();
    playback.Step();
    playback.Stop();
    EXPECT_TRUE(playback.State() == PlaybackState::Stopped);
    EXPECT_FALSE(playback.TakeStep());
    playback.Pause();
    EXPECT_TRUE(playback.State() == PlaybackState::Stopped);
    playback.Step();
    EXPECT_TRUE(playback.State() == PlaybackState::Paused);
    EXPECT_TRUE(playback.TakeStep());
    playback.Play();
    EXPECT_TRUE(playback.State() == PlaybackState::Playing);
  }

  // 10. El delta de un paso es un frame al límite de FPS (60 sin límite) y respeta el tope del delta real.
  {
    const sf::Time maximum = sf::seconds(0.03f);
    EXPECT_TRUE(Playback::StepDelta(120, maximum) == sf::seconds(1.f / 120.f));
    EXPECT_TRUE(Playback::StepDelta(0, maximum) == sf::seconds(1.f / 60.f));
    EXPECT_TRUE(Playback::StepDelta(10, maximum) == maximum);
  }

  // 11. Las posiciones del ratón pasan al origen de la textura, también fuera de ella; botón y rueda se conservan.
  {
    const sf::Vector2i origin{300, 40};
    const sf::Event moved = ToTargetCoordinates(sf::Event::MouseMoved{{310, 45}}, origin);
    EXPECT_TRUE(moved.getIf<sf::Event::MouseMoved>() && moved.getIf<sf::Event::MouseMoved>()->position == sf::Vector2i(10, 5));

    const sf::Event pressed = ToTargetCoordinates(sf::Event::MouseButtonPressed{sf::Mouse::Button::Right, {1199, 639}}, origin);
    const auto *down = pressed.getIf<sf::Event::MouseButtonPressed>();
    EXPECT_TRUE(down && down->button == sf::Mouse::Button::Right && down->position == sf::Vector2i(899, 599));

    const sf::Event released = ToTargetCoordinates(sf::Event::MouseButtonReleased{sf::Mouse::Button::Left, {300, 40}}, origin);
    const auto *up = released.getIf<sf::Event::MouseButtonReleased>();
    EXPECT_TRUE(up && up->button == sf::Mouse::Button::Left && up->position == sf::Vector2i(0, 0));

    const sf::Event wheel = ToTargetCoordinates(sf::Event::MouseWheelScrolled{sf::Mouse::Wheel::Horizontal, -2.5f, {350, 90}}, origin);
    const auto *scrolled = wheel.getIf<sf::Event::MouseWheelScrolled>();
    EXPECT_TRUE(scrolled && scrolled->wheel == sf::Mouse::Wheel::Horizontal && scrolled->delta == -2.5f &&
                scrolled->position == sf::Vector2i(50, 50));

    const sf::Event outside = ToTargetCoordinates(sf::Event::MouseMoved{{10, 10}}, origin);
    EXPECT_TRUE(outside.getIf<sf::Event::MouseMoved>()->position == sf::Vector2i(-290, -30));
  }

  // 12. El tacto se traslada igual y conserva el dedo.
  {
    const sf::Vector2i origin{-20, 15};
    const sf::Event began = ToTargetCoordinates(sf::Event::TouchBegan{3, {0, 15}}, origin);
    const auto *touch = began.getIf<sf::Event::TouchBegan>();
    EXPECT_TRUE(touch && touch->finger == 3 && touch->position == sf::Vector2i(20, 0));
    const sf::Event touched = ToTargetCoordinates(sf::Event::TouchMoved{3, {5, 20}}, origin);
    EXPECT_TRUE(touched.getIf<sf::Event::TouchMoved>() && touched.getIf<sf::Event::TouchMoved>()->position == sf::Vector2i(25, 5));
    const sf::Event ended = ToTargetCoordinates(sf::Event::TouchEnded{3, {-20, 15}}, origin);
    EXPECT_TRUE(ended.getIf<sf::Event::TouchEnded>() && ended.getIf<sf::Event::TouchEnded>()->position == sf::Vector2i(0, 0));
  }

  // 13. Los eventos sin posición pasan tal cual, y con el origen en la esquina de la ventana nada cambia.
  {
    const sf::Vector2i origin{300, 40};
    const sf::Event key = ToTargetCoordinates(
        sf::Event::KeyPressed{.code = sf::Keyboard::Key::Escape, .scancode = sf::Keyboard::Scan::Escape, .alt = true}, origin);
    EXPECT_TRUE(key.getIf<sf::Event::KeyPressed>() && key.getIf<sf::Event::KeyPressed>()->scancode == sf::Keyboard::Scan::Escape &&
                key.getIf<sf::Event::KeyPressed>()->alt);
    const sf::Event resized = ToTargetCoordinates(sf::Event::Resized{{1280, 720}}, origin);
    EXPECT_TRUE(resized.getIf<sf::Event::Resized>() && resized.getIf<sf::Event::Resized>()->size == sf::Vector2u(1280, 720));
    const sf::Event raw = ToTargetCoordinates(sf::Event::MouseMovedRaw{{3, -4}}, origin);
    EXPECT_TRUE(raw.getIf<sf::Event::MouseMovedRaw>() && raw.getIf<sf::Event::MouseMovedRaw>()->delta == sf::Vector2i(3, -4));
    const sf::Event text = ToTargetCoordinates(Text(U'ñ'), origin);
    EXPECT_TRUE(text.getIf<sf::Event::TextEntered>() && text.getIf<sf::Event::TextEntered>()->unicode == U'ñ');
    EXPECT_TRUE(ToTargetCoordinates(sf::Event::FocusLost{}, origin).is<sf::Event::FocusLost>());

    const sf::Event same = ToTargetCoordinates(sf::Event::MouseMoved{{12, 34}}, {});
    EXPECT_TRUE(same.getIf<sf::Event::MouseMoved>() && same.getIf<sf::Event::MouseMoved>()->position == sf::Vector2i(12, 34));
  }

  // 14. Filtro de repeticiones: la primera pulsación y su carácter pasan; las repeticiones y el carácter que traen, no.
  {
    KeyRepeatFilter filter;
    EXPECT_TRUE(filter.Accept(Press(sf::Keyboard::Scan::A)));
    EXPECT_TRUE(filter.Accept(Text(U'a')));
    EXPECT_FALSE(filter.Accept(Press(sf::Keyboard::Scan::A)));
    EXPECT_FALSE(filter.Accept(Text(U'a')));
    EXPECT_FALSE(filter.Accept(Press(sf::Keyboard::Scan::A)));
    EXPECT_FALSE(filter.Accept(Text(U'a')));
    EXPECT_TRUE(filter.Accept(Release(sf::Keyboard::Scan::A)));
    EXPECT_TRUE(filter.Accept(Press(sf::Keyboard::Scan::A))); // soltada, la siguiente pulsación es nueva
    EXPECT_TRUE(filter.Accept(Text(U'a')));
  }

  // 15. Cada tecla lleva su cuenta: mantener una no frena la pulsación de otra.
  {
    KeyRepeatFilter filter;
    EXPECT_TRUE(filter.Accept(Press(sf::Keyboard::Scan::LShift)));
    EXPECT_TRUE(filter.Accept(Press(sf::Keyboard::Scan::B)));
    EXPECT_TRUE(filter.Accept(Text(U'B')));
    EXPECT_FALSE(filter.Accept(Press(sf::Keyboard::Scan::LShift)));
    EXPECT_TRUE(filter.Accept(Release(sf::Keyboard::Scan::B)));
    EXPECT_TRUE(filter.Accept(Press(sf::Keyboard::Scan::B)));
  }

  // 16. Solo se descarta el carácter que llega justo detrás de la repetición; uno escrito sin tecla (IME) pasa.
  {
    KeyRepeatFilter filter;
    EXPECT_TRUE(filter.Accept(Press(sf::Keyboard::Scan::A)));
    EXPECT_FALSE(filter.Accept(Press(sf::Keyboard::Scan::A)));
    EXPECT_TRUE(filter.Accept(sf::Event::MouseMoved{{1, 1}}));
    EXPECT_TRUE(filter.Accept(Text(U'é')));
    EXPECT_TRUE(filter.Accept(Text(U'é')));
  }

  // 17. Reset olvida las teclas pulsadas: tras perder el foco su suelta no llega y la siguiente pulsación debe pasar.
  {
    KeyRepeatFilter filter;
    EXPECT_TRUE(filter.Accept(Press(sf::Keyboard::Scan::Space)));
    filter.Reset();
    EXPECT_TRUE(filter.Accept(Press(sf::Keyboard::Scan::Space)));
  }

  // 18. Una tecla sin código no se puede seguir y pasa siempre; el resto de eventos también pasa.
  {
    KeyRepeatFilter filter;
    EXPECT_TRUE(filter.Accept(Press(sf::Keyboard::Scan::Unknown)));
    EXPECT_TRUE(filter.Accept(Press(sf::Keyboard::Scan::Unknown)));
    EXPECT_TRUE(filter.Accept(Release(sf::Keyboard::Scan::Unknown)));
    EXPECT_TRUE(filter.Accept(sf::Event::MouseButtonPressed{sf::Mouse::Button::Left, {0, 0}}));
    EXPECT_TRUE(filter.Accept(sf::Event::JoystickButtonPressed{0, 1}));
  }

  return TestSupport::Result();
}
