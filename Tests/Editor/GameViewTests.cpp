// Vista de juego con el juego Probe.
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

  // Imagen de la vista en el último frame.
  std::optional<AeEditor::UiRect> ViewRect(Session &session) {
    std::optional<AeEditor::UiRect> rect = session.App().Probe().Find("game.view");
    if (rect) {
      const ImVec2 origin = session.Origin();
      rect->min = ImVec2(rect->min.x - origin.x, rect->min.y - origin.y);
      rect->max = ImVec2(rect->max.x - origin.x, rect->max.y - origin.y);
    }
    return rect;
  }

  // Updates de Probe en tantos frames.
  int UpdatesIn(Session &session, int frames) {
    const int before = Probe::counters.updates;
    session.Frames(frames);
    return Probe::counters.updates - before;
  }

  bool Visible(Session &session, const char *probe) { return session.App().Probe().Find(probe).has_value(); }

  // El cursor de la principal está oculto.
  bool CursorHidden(Session &session) { return ProbeCursor(session.Window()).handle == nullptr; }

  // El ratón se encierra en la imagen de la vista.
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

  // El clic llegó al centro de la textura.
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
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // un fallo interno termina sin diálogo
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

  const TestSupport::TempWorkspace workspace("ae_editor_game_view");
  const fs::path home = workspace.Root() / "editor-home";
  const fs::path run = AeProject::Text::PathFromUtf8(AE_TEST_EDITOR_RUN_DIR);
  const bool hadSave = fs::exists(run / "Content" / "Save.json");
  fs::current_path(run); // el motor lee Content/ del directorio de trabajo
  // Copia de la raíz para no abrir la del repositorio.
  const fs::path root = workspace.Root() / "Raiz de prueba";
  fs::copy(AeProject::Text::PathFromUtf8(AE_TEST_GAME_ROOT), root, fs::copy_options::recursive);

  SessionOptions options;
  options.home = home;
  options.root = root;
  options.game = AeEditor::MakeEngineGameView;
  options.panels = [](AeEditor::EditorApp &app) {
    AeEditor::AddBuiltinPanels(app);
    AeEditor::AddProjectPanels(app); // el que aporta Probe, como en ae_game_root_editor
  };
  std::optional<Placement> floating; // vista suelta al cerrar, si hay varias ventanas
  {
    Session session(options);
    EXPECT_TRUE(session.Start());
    AeEditor::EditorApp &app = session.App();
    AeEditor::GameView *game = app.Game();
    EXPECT_TRUE(app.HostsGame() && game != nullptr);
    if (game == nullptr) {
      return TestSupport::Result();
    }

    // Sin sesión arranca en el único juego, jugando.
    session.Frames(4);
    EXPECT_TRUE(game->Scene() == "Probe");
    EXPECT_TRUE(game->Playback() == PlaybackState::Playing);
    EXPECT_TRUE(app.IsPanelOpen("game"));
    EXPECT_TRUE(Visible(session, "game.view") && Visible(session, "play.play") && Visible(session, "play.game"));
    EXPECT_FALSE(Visible(session, "explorer.selector")); // el selector va en la barra de reproducción
    EXPECT_FALSE(app.GameFocused());
    // El panel del proyecto se abre con la raíz.
    EXPECT_TRUE(app.IsPanelOpen("probe.counters") && Visible(session, "probe.counters.updates"));

    // La textura coincide 1:1 con la imagen del panel.
    const std::optional<AeEditor::UiRect> rect = ViewRect(session);
    const std::optional<PresentationSurface> surface = game->Surface();
    EXPECT_TRUE(rect && surface);
    if (rect && surface) {
      EXPECT_TRUE(Near(rect->min.x, static_cast<float>(surface->position.x), 1.f) && Near(rect->min.y, static_cast<float>(surface->position.y), 1.f));
      EXPECT_TRUE(Near(rect->max.x - rect->min.x, static_cast<float>(surface->size.x), 1.f) &&
                  Near(rect->max.y - rect->min.y, static_cast<float>(surface->size.y), 1.f));
      EXPECT_TRUE(game->Texture().getSize() == surface->size);
    }

    // Por defecto sin foco la escena sigue.
    EXPECT_TRUE(UpdatesIn(session, 10) == 10);

    // En pausa cada Paso da un Update.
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

    // Detener vuelve al menú y espera.
    EXPECT_TRUE(session.Click("play.stop"));
    EXPECT_TRUE(game->Playback() == PlaybackState::Stopped);
    EXPECT_TRUE(game->Scene() == "Menu");
    EXPECT_TRUE(app.View().CurrentGame() == "Probe");

    // El selector lleva la vista al juego.
    EXPECT_TRUE(session.Click("play.game"));
    EXPECT_TRUE(session.Click("play.game.Probe"));
    EXPECT_TRUE(game->Scene() == "Probe");
    EXPECT_TRUE(UpdatesIn(session, 10) == 0);
    EXPECT_TRUE(session.Click("play.play"));
    EXPECT_TRUE(UpdatesIn(session, 10) == 10);

    // Un clic da foco y llega en coordenadas de textura.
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

    // Con foco manda la escena y Probe oculta el cursor.
    EXPECT_TRUE(CursorHidden(session));

    // Con foco el teclado va solo al juego.
    {
      const int keys = Probe::counters.keys;
      session.Key('A', sf::Keyboard::Scan::A);
      EXPECT_TRUE(Probe::counters.keys == keys + 1);
      session.Key('A', sf::Keyboard::Scan::A, false, false, 3); // mantenida, una pulsación y dos repeticiones
      EXPECT_TRUE(Probe::counters.keys == keys + 2);
    }

    // Esc abre y cierra la pausa del juego.
    session.Key(VK_ESCAPE, sf::Keyboard::Scan::Escape);
    EXPECT_TRUE(game->PauseMenuOpen());
    EXPECT_TRUE(UpdatesIn(session, 10) == 0);
    EXPECT_FALSE(CursorHidden(session));
    session.Key(VK_ESCAPE, sf::Keyboard::Scan::Escape);
    EXPECT_FALSE(game->PauseMenuOpen());
    EXPECT_TRUE(UpdatesIn(session, 10) == 10);

    // Alt+Enter maximiza la vista sin recrear la ventana.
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

    // Mayús+F1 devuelve el foco y el cursor.
    {
      const int keys = Probe::counters.keys;
      session.Key(VK_F1, sf::Keyboard::Scan::F1, true);
      EXPECT_TRUE(session.Until([&app] { return !app.GameFocused(); }));
      session.Key('A', sf::Keyboard::Scan::A);
      EXPECT_TRUE(Probe::counters.keys == keys);
      EXPECT_FALSE(CursorHidden(session));
    }

    // Un clic fuera también devuelve el foco.
    EXPECT_TRUE(session.Click("game.view"));
    EXPECT_TRUE(app.GameFocused());
    EXPECT_TRUE(session.Click("explorer.game.Probe"));
    EXPECT_FALSE(app.GameFocused());

    // Con esa preferencia solo avanza con foco.
    session.Run([&app] { app.PreferencesState().SetPauseWithoutGameFocus(true); }, 2);
    EXPECT_TRUE(UpdatesIn(session, 10) == 0);
    EXPECT_TRUE(session.Click("game.view"));
    EXPECT_TRUE(app.GameFocused());
    EXPECT_TRUE(UpdatesIn(session, 10) == 10);
    session.Key(VK_F1, sf::Keyboard::Scan::F1, true);
    session.Run([&app] { app.PreferencesState().SetPauseWithoutGameFocus(false); }, 2);
    EXPECT_TRUE(UpdatesIn(session, 10) == 10);

    // El ratón encerrado se limita a la vista.
    Probe::control.capture = true;
    session.Frames(4);
    EXPECT_FALSE(session.Confined().has_value()); // sin foco de juego el motor lo suelta
    EXPECT_TRUE(session.Click("game.view"));
    session.Frames(2);
    EXPECT_TRUE(ConfinedToView(session));
    // La pausa suelta el ratón y al cerrarla lo encierra.
    session.Key(VK_ESCAPE, sf::Keyboard::Scan::Escape);
    session.Frames(2);
    EXPECT_FALSE(session.Confined().has_value());
    session.Key(VK_ESCAPE, sf::Keyboard::Scan::Escape);
    session.Frames(2);
    EXPECT_TRUE(ConfinedToView(session));
    // Mayús+F1 siempre suelta el ratón.
    session.Key(VK_F1, sf::Keyboard::Scan::F1, true);
    session.Frames(2);
    EXPECT_FALSE(session.Confined().has_value());
    Probe::control.capture = false;
    session.Frames(2);

    // La vista suelta sigue las mismas reglas.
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
        // La imagen sigue 1:1 aunque quede fuera.
        const std::optional<AeEditor::UiRect> view = ViewRect(session);
        const std::optional<PresentationSurface> now = game->Surface();
        EXPECT_TRUE(view && now && game->Texture().getSize() == now->size);
        if (view && now) {
          EXPECT_TRUE(Near(view->min.x, static_cast<float>(now->position.x), 1.f) && Near(view->min.y, static_cast<float>(now->position.y), 1.f));
          EXPECT_TRUE(view->min.x >= session.Display().x || view->max.x <= 0.f || view->min.y >= session.Display().y || view->max.y <= 0.f);
        }
        // Un clic en la vista suelta da el foco.
        const int clicks = Probe::counters.clicks;
        EXPECT_TRUE(session.Click("game.view"));
        EXPECT_TRUE(app.GameFocused() && Probe::counters.clicks == clicks + 1);
        EXPECT_TRUE(ClickAtCenter(view, now));
        // En el panel suelto la vista oculta el cursor.
        EXPECT_TRUE(ProbeCursor(panel).handle == nullptr);
        EXPECT_FALSE(CursorHidden(session));
        const int keys = Probe::counters.keys;
        session.Key('A', sf::Keyboard::Scan::A);
        EXPECT_TRUE(Probe::counters.keys == keys + 1);
        // El ratón queda en la imagen del panel.
        Probe::control.capture = true;
        session.Frames(4);
        EXPECT_TRUE(ConfinedToView(session));
        // Encerrado, el cursor tampoco se ve en el borde.
        if (const std::optional<AeEditor::UiRect> image = session.App().Probe().Find("game.view")) {
          session.Move(ImVec2(image->max.x - 1.f, std::round((image->min.y + image->max.y) * 0.5f)), 2);
          EXPECT_TRUE(ProbeCursor(panel).handle == nullptr);
        }
        Probe::control.capture = false;
        session.Frames(4);
        EXPECT_FALSE(session.Confined().has_value());
        // Mayús+F1 devuelve foco y cursor en el panel.
        session.Key(VK_F1, sf::Keyboard::Scan::F1, true);
        EXPECT_TRUE(session.Until([&app] { return !app.GameFocused(); }));
        EXPECT_TRUE(ProbeCursor(panel).handle != nullptr);
        floating = session.Where("game");
      }
    }

    // «Abrir juego» también lleva el juego a la vista.
    EXPECT_TRUE(session.Click("play.stop"));
    EXPECT_TRUE(game->Scene() == "Menu");
    session.Run([&app] { app.OpenGameDialog(); }, 4);
    EXPECT_TRUE(session.Click("opengame.Probe"));
    EXPECT_TRUE(game->Scene() == "Probe");

    // Al cerrar, la sesión guarda la escena.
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

  // Al reabrir arranca en la escena guardada.
  {
    Session session(options);
    EXPECT_TRUE(session.Start());
    AeEditor::GameView *game = session.App().Game();
    EXPECT_TRUE(game != nullptr && game->Scene() == "Menu");
    EXPECT_TRUE(session.App().View().CurrentGame() == "Probe");
    // La vista suelta vuelve a su monitor y sitio.
    if (floating) {
      session.Frames(4);
      const Placement back = session.Where("game");
      EXPECT_TRUE(back.shown && !back.inMainViewport && SameRect(back, *floating, 2.f) && Reachable(session, back));
    }
  }

  // Con el juego en la vista, los frames esperan durmiendo.
  {
    SessionOptions paced = options;
    paced.verticalSync = true;
    Session session(paced);
    EXPECT_TRUE(session.Start());
    AeEditor::EditorApp &app = session.App();
    session.Run([&app] { app.ResetLayout(); }, 8); // la vista dentro de la principal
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
    EXPECT_TRUE(wall >= 200.0); // algo espera, como mucho 250 frames por segundo
    EXPECT_TRUE(used < wall * 0.5);
  }

  // La prueba no deja archivos del jugador.
  EXPECT_TRUE(hadSave || !fs::exists(run / "Content" / "Save.json"));

  return TestSupport::Result();
}
