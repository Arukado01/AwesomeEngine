// Vista de juego (ED-08, 4C.7) con el juego Probe: panel, reproducción, foco, cursor (R29), Alt+Enter, selector y sesión.
#include "Editor/ProjectPanels.h"
#include "Editor/RootEditor.h"
#include "EditorSession.h"
#include "Probe.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace {
  using namespace EditorTest;

  // La imagen de la vista en el área cliente de la principal, según lo que marcó su panel en el último frame.
  std::optional<AeEditor::UiRect> ViewRect(Session &session) {
    std::optional<AeEditor::UiRect> rect = session.App().Probe().Find("game.view");
    if (rect) {
      const ImVec2 origin = session.Origin();
      rect->min = ImVec2(rect->min.x - origin.x, rect->min.y - origin.y);
      rect->max = ImVec2(rect->max.x - origin.x, rect->max.y - origin.y);
    }
    return rect;
  }

  // Cuántos Update da la escena de Probe en ese número de frames.
  int UpdatesIn(Session &session, int frames) {
    const int before = Probe::counters.updates;
    session.Frames(frames);
    return Probe::counters.updates - before;
  }

  bool Visible(Session &session, const char *probe) { return session.App().Probe().Find(probe).has_value(); }

  // El cursor que pone la ventana principal está oculto: la escena manda dentro de la vista (R29).
  bool CursorHidden(Session &session) { return ProbeCursor(session.Window()).handle == nullptr; }

  // Donde el editor encerraría el ratón (4E.4) es la imagen de la vista, en coordenadas de pantalla.
  bool ConfinedToView(Session &session) {
    const std::optional<AeEditor::UiRect> view = ViewRect(session);
    const std::optional<AeEditor::ScreenRect> &area = session.Confined();
    if (!view || !area) {
      return false;
    }
    POINT origin{0, 0};
    ClientToScreen(session.Window(), &origin);
    return Near(static_cast<float>(area->x), static_cast<float>(origin.x) + view->min.x) &&
           Near(static_cast<float>(area->y), static_cast<float>(origin.y) + view->min.y) &&
           Near(static_cast<float>(area->width), view->max.x - view->min.x) && Near(static_cast<float>(area->height), view->max.y - view->min.y);
  }

  // El clic llegó al juego en las coordenadas de su textura: el centro de la imagen menos la esquina de la superficie.
  bool ClickAtCenter(const std::optional<AeEditor::UiRect> &view, const std::optional<PresentationSurface> &surface) {
    if (!view || !surface) {
      return false;
    }
    const ImVec2 center((view->min.x + view->max.x) * 0.5f, (view->min.y + view->max.y) * 0.5f);
    return Near(static_cast<float>(Probe::counters.lastClick.x), center.x - static_cast<float>(surface->position.x), 1.5f) &&
           Near(static_cast<float>(Probe::counters.lastClick.y), center.y - static_cast<float>(surface->position.y), 1.5f);
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // una comprobación interna fallida termina la prueba sin abrir un diálogo
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

  const TestSupport::TempWorkspace workspace("ae_editor_game_view");
  const fs::path home = workspace.Root() / "editor-home";
  const fs::path run = AeProject::Text::PathFromUtf8(AE_TEST_EDITOR_RUN_DIR);
  const bool hadSave = fs::exists(run / "Content" / "Save.json");
  fs::current_path(run); // TempWorkspace trabaja en su carpeta; el motor, como el juego independiente, lee Content/ del directorio de trabajo
  // Una copia de la raíz de prueba: el editor solo la lee, pero la del repositorio no se abre.
  const fs::path root = workspace.Root() / "Raiz de prueba";
  fs::copy(AeProject::Text::PathFromUtf8(AE_TEST_GAME_ROOT), root, fs::copy_options::recursive);

  SessionOptions options;
  options.home = home;
  options.root = root;
  options.game = AeEditor::MakeEngineGameView;
  options.panels = [](AeEditor::EditorApp &app) {
    AeEditor::AddBuiltinPanels(app);
    AeEditor::AddProjectPanels(app); // el que aporta Probe (R31), como en ae_game_root_editor
  };
  std::optional<Placement> floating; // la vista suelta al cerrar la primera sesión (4E.4), si el build admite varias ventanas
  {
    Session session(options);
    EXPECT_TRUE(session.Start());
    AeEditor::EditorApp &app = session.App();
    AeEditor::GameView *game = app.Game();
    EXPECT_TRUE(app.HostsGame() && game != nullptr);
    if (game == nullptr) {
      return TestSupport::Result();
    }

    // 1. Sin sesión, una raíz con un solo juego arranca en él, jugando, con la vista en su panel y la barra de reproducción.
    session.Frames(4);
    EXPECT_TRUE(game->Scene() == "Probe");
    EXPECT_TRUE(game->Playback() == PlaybackState::Playing);
    EXPECT_TRUE(app.IsPanelOpen("game"));
    EXPECT_TRUE(Visible(session, "game.view") && Visible(session, "play.play") && Visible(session, "play.game"));
    EXPECT_FALSE(Visible(session, "explorer.selector")); // con vista de juego, el selector está en la barra de reproducción
    EXPECT_FALSE(app.GameFocused());
    // El panel que aporta el proyecto (R31) se registra como los del editor, se abre con la raíz y lee la escena.
    EXPECT_TRUE(app.IsPanelOpen("probe.counters") && Visible(session, "probe.counters.updates"));

    // 2. La textura mide lo mismo que la imagen del panel y está donde se ve: 1:1, sin estirarse.
    const std::optional<AeEditor::UiRect> rect = ViewRect(session);
    const std::optional<PresentationSurface> surface = game->Surface();
    EXPECT_TRUE(rect && surface);
    if (rect && surface) {
      EXPECT_TRUE(Near(rect->min.x, static_cast<float>(surface->position.x), 1.f) && Near(rect->min.y, static_cast<float>(surface->position.y), 1.f));
      EXPECT_TRUE(Near(rect->max.x - rect->min.x, static_cast<float>(surface->size.x), 1.f) &&
                  Near(rect->max.y - rect->min.y, static_cast<float>(surface->size.y), 1.f));
      EXPECT_TRUE(game->Texture().getSize() == surface->size);
    }

    // 3. Sin foco de juego la escena sigue avanzando: es lo predeterminado (Docs 12 §10).
    EXPECT_TRUE(UpdatesIn(session, 10) == 10);

    // 4. En pausa no avanza y cada Paso es exactamente un Update; Jugar la reanuda.
    EXPECT_TRUE(session.Click("play.pause"));
    EXPECT_TRUE(game->Playback() == PlaybackState::Paused);
    EXPECT_TRUE(UpdatesIn(session, 10) == 0);
    {
      const int before = Probe::counters.updates;
      EXPECT_TRUE(session.Click("play.step"));
      EXPECT_TRUE(Probe::counters.updates - before == 1);
    }
    EXPECT_TRUE(session.Click("play.play"));
    EXPECT_TRUE(game->Playback() == PlaybackState::Playing);
    EXPECT_TRUE(UpdatesIn(session, 10) == 10);

    // 5. Detener vuelve al menú con el cambio de escena ordinario y nada avanza hasta jugar. El menú no es un juego de la raíz.
    EXPECT_TRUE(session.Click("play.stop"));
    EXPECT_TRUE(game->Playback() == PlaybackState::Stopped);
    EXPECT_TRUE(game->Scene() == "Menu");
    EXPECT_TRUE(app.View().CurrentGame() == "Probe");

    // 6. El selector lleva la vista al juego aunque ya fuera el activo de la raíz; detenida, la escena no avanza.
    EXPECT_TRUE(session.Click("play.game"));
    EXPECT_TRUE(session.Click("play.game.Probe"));
    EXPECT_TRUE(game->Scene() == "Probe");
    EXPECT_TRUE(UpdatesIn(session, 10) == 0);
    EXPECT_TRUE(session.Click("play.play"));
    EXPECT_TRUE(UpdatesIn(session, 10) == 10);

    // 7. Un clic en la vista da el foco de juego y también llega al juego, en las coordenadas de su textura.
    {
      const std::optional<AeEditor::UiRect> view = ViewRect(session);
      const std::optional<PresentationSurface> now = game->Surface();
      const int clicks = Probe::counters.clicks;
      EXPECT_TRUE(session.Click("game.view"));
      EXPECT_TRUE(app.GameFocused());
      EXPECT_TRUE(Probe::counters.clicks == clicks + 1);
      EXPECT_TRUE(view && now);
      if (view && now) {
        const ImVec2 center((view->min.x + view->max.x) * 0.5f, (view->min.y + view->max.y) * 0.5f);
        EXPECT_TRUE(Near(static_cast<float>(Probe::counters.lastClick.x), center.x - static_cast<float>(now->position.x), 1.5f));
        EXPECT_TRUE(Near(static_cast<float>(Probe::counters.lastClick.y), center.y - static_cast<float>(now->position.y), 1.5f));
      }
    }

    // 8. R29: con foco de juego y el ratón sobre la vista manda la escena. Probe oculta su cursor: no se ve ninguno.
    EXPECT_TRUE(CursorHidden(session));

    // 9. Con foco, el teclado va solo al juego y sin las repeticiones que genera la ventana del editor.
    {
      const int keys = Probe::counters.keys;
      session.Key('A', sf::Keyboard::Scan::A);
      EXPECT_TRUE(Probe::counters.keys == keys + 1);
      session.Key('A', sf::Keyboard::Scan::A, false, false, 3); // mantenida: una pulsación y dos repeticiones
      EXPECT_TRUE(Probe::counters.keys == keys + 2);
    }

    // 10. Esc abre la pausa del propio juego: no avanza y el cursor se ve para usarla. Otro Esc la cierra.
    session.Key(VK_ESCAPE, sf::Keyboard::Scan::Escape);
    EXPECT_TRUE(game->PauseMenuOpen());
    EXPECT_TRUE(UpdatesIn(session, 10) == 0);
    EXPECT_FALSE(CursorHidden(session));
    session.Key(VK_ESCAPE, sf::Keyboard::Scan::Escape);
    EXPECT_FALSE(game->PauseMenuOpen());
    EXPECT_TRUE(UpdatesIn(session, 10) == 10);

    // 11. Alt+Enter maximiza la vista sin recrear la ventana, y la textura pasa a medir el área entera; otro la devuelve.
    {
      const std::optional<AeEditor::UiRect> before = ViewRect(session);
      session.Key(VK_RETURN, sf::Keyboard::Scan::Enter, false, true);
      session.Frames(4);
      EXPECT_TRUE(app.ViewMaximized());
      const std::optional<AeEditor::UiRect> maximized = ViewRect(session);
      EXPECT_TRUE(before && maximized);
      if (before && maximized) {
        EXPECT_TRUE(Near(maximized->max.x - maximized->min.x, session.Display().x, 1.f));
        EXPECT_TRUE(maximized->max.y - maximized->min.y > before->max.y - before->min.y);
        EXPECT_TRUE(Near(static_cast<float>(game->Texture().getSize().x), maximized->max.x - maximized->min.x, 1.f));
      }
      session.Key(VK_RETURN, sf::Keyboard::Scan::Enter, false, true);
      session.Frames(4);
      EXPECT_FALSE(app.ViewMaximized());
      const std::optional<AeEditor::UiRect> restored = ViewRect(session);
      EXPECT_TRUE(before && restored && Near(restored->max.x - restored->min.x, before->max.x - before->min.x, 1.f));
    }

    // 12. Mayús+F1 devuelve el foco al editor sin llegar al juego: el teclado ya no le llega y el cursor vuelve a verse.
    {
      const int keys = Probe::counters.keys;
      session.Key(VK_F1, sf::Keyboard::Scan::F1, true);
      EXPECT_FALSE(app.GameFocused());
      session.Key('A', sf::Keyboard::Scan::A);
      EXPECT_TRUE(Probe::counters.keys == keys);
      EXPECT_FALSE(CursorHidden(session));
    }

    // 13. Un clic fuera de la vista también lo devuelve: aquí, en el Explorador.
    EXPECT_TRUE(session.Click("game.view"));
    EXPECT_TRUE(app.GameFocused());
    EXPECT_TRUE(session.Click("explorer.game.Probe"));
    EXPECT_FALSE(app.GameFocused());

    // 14. Con la preferencia de pausar sin foco de juego, la escena solo avanza con él.
    session.Run([&app] { app.PreferencesState().SetPauseWithoutGameFocus(true); }, 2);
    EXPECT_TRUE(UpdatesIn(session, 10) == 0);
    EXPECT_TRUE(session.Click("game.view"));
    EXPECT_TRUE(app.GameFocused());
    EXPECT_TRUE(UpdatesIn(session, 10) == 10);
    session.Key(VK_F1, sf::Keyboard::Scan::F1, true);
    session.Run([&app] { app.PreferencesState().SetPauseWithoutGameFocus(false); }, 2);
    EXPECT_TRUE(UpdatesIn(session, 10) == 10);

    // 15. 4E.4: si la escena encierra el ratón, el editor lo encierra en la imagen de la vista, y solo con foco de juego.
    Probe::control.capture = true;
    session.Frames(4);
    EXPECT_FALSE(session.Confined().has_value()); // sin foco de juego el motor lo suelta
    EXPECT_TRUE(session.Click("game.view"));
    session.Frames(2);
    EXPECT_TRUE(ConfinedToView(session));
    // La pausa del propio juego (Esc) lo suelta para poder usarla; al cerrarla lo vuelve a encerrar.
    session.Key(VK_ESCAPE, sf::Keyboard::Scan::Escape);
    session.Frames(2);
    EXPECT_FALSE(session.Confined().has_value());
    session.Key(VK_ESCAPE, sf::Keyboard::Scan::Escape);
    session.Frames(2);
    EXPECT_TRUE(ConfinedToView(session));
    // Mayús+F1 lo suelta siempre: con el ratón encerrado, es la salida.
    session.Key(VK_F1, sf::Keyboard::Scan::F1, true);
    session.Frames(2);
    EXPECT_FALSE(session.Confined().has_value());
    Probe::control.capture = false;
    session.Frames(2);

    // 16. 4E.4: la vista en un panel fuera de la principal, en su propia ventana: las mismas reglas de imagen, foco, cursor y ratón.
    if (app.ViewportsActive()) {
      const Placement docked = session.Where("game");
      const std::optional<ImVec2> spot = OutsideSpot(session.Window(), ImVec2(docked.max.x - docked.min.x, docked.max.y - docked.min.y));
      EXPECT_TRUE(spot.has_value());
      if (spot) {
        session.Drag(Handle(docked), [spot] { return *spot; });
        session.Frames(4);
        const Placement out = session.Where("game");
        const HWND panel = session.WindowOf(out);
        EXPECT_TRUE(out.shown && !out.inMainViewport && panel != nullptr && panel != session.Window());
        // La imagen sigue 1:1 y la superficie apunta a ella, aunque quede fuera del área cliente de la principal.
        const std::optional<AeEditor::UiRect> view = ViewRect(session);
        const std::optional<PresentationSurface> now = game->Surface();
        EXPECT_TRUE(view && now && game->Texture().getSize() == now->size);
        if (view && now) {
          EXPECT_TRUE(Near(view->min.x, static_cast<float>(now->position.x), 1.f) && Near(view->min.y, static_cast<float>(now->position.y), 1.f));
          EXPECT_TRUE(view->min.x >= session.Display().x || view->max.x <= 0.f || view->min.y >= session.Display().y || view->max.y <= 0.f);
        }
        // Un clic en la vista suelta da el foco y llega al juego en las coordenadas de su textura.
        const int clicks = Probe::counters.clicks;
        EXPECT_TRUE(session.Click("game.view"));
        EXPECT_TRUE(app.GameFocused() && Probe::counters.clicks == clicks + 1);
        EXPECT_TRUE(ClickAtCenter(view, now));
        // R29 en la ventana del panel: sobre la vista no se ve el cursor del sistema; en la principal, sí.
        EXPECT_TRUE(ProbeCursor(panel).handle == nullptr);
        EXPECT_FALSE(CursorHidden(session));
        const int keys = Probe::counters.keys;
        session.Key('A', sf::Keyboard::Scan::A);
        EXPECT_TRUE(Probe::counters.keys == keys + 1);
        // El ratón que pide la escena queda en la imagen, dentro de la ventana del panel.
        Probe::control.capture = true;
        session.Frames(4);
        EXPECT_TRUE(ConfinedToView(session));
        // En el borde de la imagen Dear ImGui ve el borde del panel y no la imagen: encerrado, el cursor tampoco se ve ahí.
        if (const std::optional<AeEditor::UiRect> image = session.App().Probe().Find("game.view")) {
          session.Move(ImVec2(image->max.x - 1.f, std::round((image->min.y + image->max.y) * 0.5f)), 2);
          EXPECT_TRUE(ProbeCursor(panel).handle == nullptr);
        }
        Probe::control.capture = false;
        session.Frames(4);
        EXPECT_FALSE(session.Confined().has_value());
        // Mayús+F1 devuelve el foco y el cursor vuelve a verse en el panel.
        session.Key(VK_F1, sf::Keyboard::Scan::F1, true);
        EXPECT_FALSE(app.GameFocused());
        EXPECT_TRUE(ProbeCursor(panel).handle != nullptr);
        floating = session.Where("game");
      }
    }

    // 17. «Archivo → Abrir juego» también lleva el juego a la vista desde el menú.
    EXPECT_TRUE(session.Click("play.stop"));
    EXPECT_TRUE(game->Scene() == "Menu");
    session.Run([&app] { app.OpenGameDialog(); }, 4);
    EXPECT_TRUE(session.Click("opengame.Probe"));
    EXPECT_TRUE(game->Scene() == "Probe");

    // 18. Se deja en el menú, elegido en el selector, y se cierra el editor: la sesión de la raíz guarda la escena.
    EXPECT_TRUE(session.Click("play.game"));
    EXPECT_TRUE(session.Click("play.game.Menu"));
    EXPECT_TRUE(game->Scene() == "Menu");
  }
  {
    AeEditor::LayoutStore store(home, AeEditor::RootSessionFile(home, root));
    AeEditor::Session saved;
    EXPECT_TRUE(store.LoadSession(saved).status == AeEditor::DocumentStatus::Ok);
    EXPECT_TRUE(saved.scene == "Menu");
  }

  // 19. Al reabrir arranca en la escena guardada, aunque el juego activo de la raíz sea otro.
  {
    Session session(options);
    EXPECT_TRUE(session.Start());
    AeEditor::GameView *game = session.App().Game();
    EXPECT_TRUE(game != nullptr && game->Scene() == "Menu");
    EXPECT_TRUE(session.App().View().CurrentGame() == "Probe");
    // 4E.4: la vista que quedó suelta vuelve a su monitor, en su propia ventana y en el mismo sitio.
    if (floating) {
      session.Frames(4);
      const Placement back = session.Where("game");
      EXPECT_TRUE(back.shown && !back.inMainViewport && SameRect(back, *floating, 2.f) && Reachable(session, back));
    }
  }

  // 20. Con el juego en la vista, la principal espera ella misma a la pantalla, durmiendo: los frames van a su ritmo y gastan poco (H-30).
  // La espera del controlador de NVIDIA, que daba vueltas, solo aparece con el foco real, que una prueba no toma: la mide la ficha de coste.
  {
    SessionOptions paced = options;
    paced.verticalSync = true;
    Session session(paced);
    EXPECT_TRUE(session.Start());
    AeEditor::EditorApp &app = session.App();
    session.Run([&app] { app.ResetLayout(); }, 8); // la vista, dentro de la principal: la que espera a la pantalla
    EXPECT_TRUE(app.Game() != nullptr && session.Where("game").inMainViewport);
    const auto threadMs = [] {
      FILETIME creation{}, exit{}, kernel{}, user{};
      GetThreadTimes(GetCurrentThread(), &creation, &exit, &kernel, &user);
      const auto ticks = [](FILETIME time) { return (static_cast<unsigned long long>(time.dwHighDateTime) << 32) | time.dwLowDateTime; };
      return static_cast<double>(ticks(kernel) + ticks(user)) / 10000.0;
    };
    const double cpuBefore = threadMs();
    const auto start = std::chrono::steady_clock::now();
    session.Frames(60);
    const double wall = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    const double used = threadMs() - cpuBefore;
    std::printf("60 frames con el juego esperando a la pantalla: %.0f ms; procesador del hilo: %.0f ms (%.0f %%)\n", wall, used, 100.0 * used / wall);
    EXPECT_TRUE(wall >= 200.0); // algo espera: como mucho 250 frames por segundo, aunque el escritorio no espere
    EXPECT_TRUE(used < wall * 0.5);
  }

  // La prueba no deja archivos del jugador en la carpeta del editor de la raíz de prueba.
  EXPECT_TRUE(hadSave || !fs::exists(run / "Content" / "Save.json"));

  return TestSupport::Result();
}
