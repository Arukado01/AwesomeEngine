// Paneles de sistemas con Probe, en vivo y por la API pública.
#include "Core/EngineConfig.h"
#include "Core/EngineContext.h"
#include "Editor/ProjectPanels.h"
#include "EditorSession.h"
#include "Probe.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <SFML/Audio/SoundBuffer.hpp>
#include <SFML/Audio/SoundChannel.hpp>
#include <SFML/Graphics/Image.hpp>

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <set>

namespace {
  using namespace EditorTest;

  // Los ocho paneles que abre Depuración.
  constexpr const char *SYSTEM_PANELS[] = {"time", "input", "audio", "animation", "particles", "save", "performance", "resources"};

  bool Visible(Session &session, const std::string &probe) { return session.App().Probe().Find(probe).has_value(); }

  // Pone el panel delante para que se dibuje.
  void Show(Session &session, const char *panel) {
    session.Run([&session, panel] { session.App().ShowPanel(panel); }, 4);
    const Placement where = session.Where(panel);
    if (!where.shown || !where.tabSelected) {
      std::fprintf(stderr, "%s no está a la vista: abierto %d, mostrado %d, acoplado %d, pestañas %d, elegida %d, nodo 0x%08X\n", panel,
                   session.App().IsPanelOpen(panel), where.shown, where.docked, where.tabs, where.tabSelected, where.node);
    }
  }

  std::optional<std::string> ReadIfAny(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
      return std::nullopt;
    }
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }

  std::string Read(const fs::path &file) { return ReadIfAny(file).value_or(std::string()); }

  bool Contains(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

  std::set<fs::path> Listing(const fs::path &folder) {
    std::set<fs::path> files;
    std::error_code error;
    for (const fs::directory_entry &entry : fs::directory_iterator(folder, error)) {
      files.insert(entry.path());
    }
    return files;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // un fallo interno termina sin diálogo
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

  const TestSupport::TempWorkspace workspace("ae_editor_system_panels");
  const fs::path home = workspace.Root() / "editor-home";
  const fs::path run = AeProject::Text::PathFromUtf8(AE_TEST_EDITOR_RUN_DIR);
  fs::current_path(run); // el motor lee Content/ del directorio de trabajo
  // Archivos del juego que la prueba restaura.
  const fs::path saveFile = run / "Content" / "Save.json";
  const std::optional<std::string> saveBefore = ReadIfAny(saveFile);
  const bool hadSlots = fs::exists(run / "Content" / "Slots");
  const std::set<fs::path> shotsBefore = Listing(run / "Content" / "Screenshots");
  const fs::path root = workspace.Root() / "Raiz de prueba";
  fs::copy(AeProject::Text::PathFromUtf8(AE_TEST_GAME_ROOT), root, fs::copy_options::recursive);
  const fs::path config = root / "Content" / "Config.json";

  std::vector<std::string> copied; // lo que el editor habría dejado en el portapapeles
  SessionOptions options;
  options.home = home;
  options.root = root;
  options.game = AeEditor::MakeEngineGameView;
  options.panels = [](AeEditor::EditorApp &app) {
    AeEditor::AddBuiltinPanels(app);
    AeEditor::AddProjectPanels(app);
  };
  options.copyText = [&copied](const std::string &text) { copied.push_back(text); };
  {
    Session session(options);
    EXPECT_TRUE(session.Start());
    AeEditor::EditorApp &app = session.App();
    AeEditor::GameView *game = app.Game();
    EXPECT_TRUE(game != nullptr);
    if (game == nullptr) {
      return TestSupport::Result();
    }
    EngineContext &engine = game->Context();
    session.Maximize(); // ventana grande para que todo quepa
    session.Frames(4);
    EXPECT_TRUE(game->Scene() == "Probe" && game->Playback() == PlaybackState::Playing);

    // Depuración abre los ocho paneles de sistemas.
    for (const char *panel : SYSTEM_PANELS) {
      EXPECT_FALSE(app.IsPanelOpen(panel));
    }
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.workspace.debug"));
    session.Frames(4);
    for (const char *panel : SYSTEM_PANELS) {
      EXPECT_TRUE(app.IsPanelOpen(panel));
    }
    EXPECT_TRUE(app.IsPanelOpen("game") && app.IsPanelOpen("details") && Visible(session, "game.view"));
    // Columna derecha con un recuadro por panel mientras quepan.
    {
      const char *column[] = {"details", "time", "input", "audio", "animation", "particles", "probe.counters"};
      constexpr int count = static_cast<int>(std::size(column));
      float minimum = 0.f;
      session.Run([&minimum] { minimum = AeEditor::DockLayout::StackedMinHeight(); }, 1);
      const Placement center = session.Where("game"); // el centro tiene el alto de las columnas
      const int boxes = std::clamp(minimum > 0.f ? static_cast<int>((center.max.y - center.min.y) / minimum) : 1, 1, count);
      for (int k = 0; k + 1 < count; ++k) {
        const Placement upper = session.Where(column[k]), lower = session.Where(column[k + 1]);
        EXPECT_TRUE(upper.docked && lower.docked && Near(upper.min.x, lower.min.x) && Near(upper.max.x, lower.max.x)); // la misma columna
        EXPECT_TRUE(boxes == 1 || upper.max.y - upper.min.y >= minimum - 1.f); // partida, ningún recuadro queda por debajo del mínimo
        if (k * boxes / count == (k + 1) * boxes / count) {
          EXPECT_TRUE(upper.node == lower.node);
        } else {
          EXPECT_TRUE(upper.node != lower.node && upper.max.y <= lower.min.y + 1.5f);
        }
      }
      std::fprintf(stderr, "Depuración: la columna derecha en %d recuadros\n", boxes);
    }

    // El reloj de juego se para con Pausa.
    Show(session, "time");
    EXPECT_TRUE(Visible(session, "time.clock.running") && Visible(session, "time.delta") && Visible(session, "time.real") && Visible(session, "time.game"));
    EXPECT_TRUE(session.Click("play.pause"));
    EXPECT_TRUE(Visible(session, "time.clock.stopped") && engine.time.IsPaused());
    EXPECT_TRUE(session.Click("play.play"));
    EXPECT_TRUE(Visible(session, "time.clock.running"));

    // Entrada muestra las acciones, neutras sin foco.
    Show(session, "input");
    for (int action = 0; action < 5; ++action) {
      EXPECT_TRUE(Visible(session, "input.action." + std::to_string(action)));
    }
    EXPECT_TRUE(Visible(session, "input.neutral.yes") && Visible(session, "input.capture.no"));
    EXPECT_TRUE(session.Click("game.view") && app.GameFocused());
    session.Frames(2);
    EXPECT_TRUE(Visible(session, "input.neutral.no") && !engine.input.IsPaused());
    session.Key(VK_F1, sf::Keyboard::Scan::F1, true); // Mayús+F1 devuelve el foco al editor
    EXPECT_TRUE(session.Until([&] { return !app.GameFocused() && Visible(session, "input.neutral.yes"); }));

    // Audio cambia los volúmenes por la API pública.
    Show(session, "audio");
    EXPECT_NEAR(engine.audio.GetGlobalVolume(), 100.0, 0.5);
    EXPECT_TRUE(session.Click("audio.global")); // el centro de la barra es la mitad
    EXPECT_NEAR(engine.audio.GetGlobalVolume(), 50.0, 1.5);
    EXPECT_TRUE(session.Click("audio.music"));
    EXPECT_NEAR(engine.audio.GetChannelVolume(AudioChannel::Music), 50.0, 1.5);
    EXPECT_NEAR(engine.audio.GetChannelVolume(AudioChannel::Effect), 100.0, 0.5);
    {
      // Una fuente muda que el panel cuenta mientras vive.
      const std::vector<std::int16_t> samples(44100, 0);
      auto buffer = std::make_shared<sf::SoundBuffer>();
      EXPECT_TRUE(buffer->loadFromSamples(samples.data(), samples.size(), 1, 44100, {sf::SoundChannel::Mono}));
      AudioGroup group = engine.audio.CreateGroup();
      EXPECT_TRUE(group.AddSound(buffer, 0.f) != nullptr);
      session.Frames(2);
      EXPECT_TRUE(Visible(session, "audio.sources.1"));
    }
    session.Frames(2);
    EXPECT_TRUE(Visible(session, "audio.sources.0"));

    // Animación y partículas muestran lo de la escena.
    Show(session, "animation");
    EXPECT_TRUE(Visible(session, "animation.count.0"));
    const AnimationHandle walk = engine.animations.Create(7);
    EXPECT_TRUE(engine.animations.Configure(walk, {0, 4, 8.f}));
    session.Frames(2);
    EXPECT_TRUE(Visible(session, "animation.count.1") && Visible(session, "animation.row." + std::to_string(walk)));
    EXPECT_TRUE(engine.animations.Remove(walk));
    session.Frames(2);
    EXPECT_TRUE(Visible(session, "animation.count.0"));
    Show(session, "particles");
    const std::string capacity = std::to_string(engine.particles.Capacity());
    EXPECT_TRUE(Visible(session, "particles.count.0." + capacity));
    for (int particle = 0; particle < 5; ++particle) {
      engine.particles.Emit({{10.f, 10.f}, {0.f, 0.f}, {0.f, 0.f}, 60.f, 60.f, 2.f, sf::Color::White});
    }
    session.Frames(2);
    EXPECT_TRUE(Visible(session, "particles.count.5." + capacity));
    engine.particles.Clear();

    // Guardado solo cambia al confirmar.
    engine.save.Set("Probe:Best", 12); // como el juego, en memoria hasta Flush
    Show(session, "save");
    EXPECT_TRUE(Visible(session, "save.key.Probe:Best") && Visible(session, "save.pending"));
    EXPECT_TRUE(ReadIfAny(saveFile) == saveBefore);
    EXPECT_TRUE(session.Click("save.edit.Probe:Best") && Visible(session, "save.value"));
    EXPECT_TRUE(session.Click("save.value"));
    session.Type(L"0"); // «12» pasa a «120»
    EXPECT_TRUE(session.Click("save.apply") && Visible(session, "save.confirm"));
    EXPECT_TRUE(session.Click("save.cancel"));
    EXPECT_TRUE(engine.save.Get("Probe:Best", 0) == 12 && ReadIfAny(saveFile) == saveBefore);
    EXPECT_TRUE(session.Click("save.apply") && session.Click("save.confirm"));
    if (engine.save.Get("Probe:Best", 0) != 120) {
      std::fprintf(stderr, "Probe:Best = %s\n", engine.save.Values().dump().c_str());
    }
    EXPECT_TRUE(engine.save.Get("Probe:Best", 0) == 120 && !engine.save.HasPendingChanges());
    EXPECT_TRUE(nlohmann::json::parse(Read(saveFile)).value("Probe:Best", 0) == 120);
    EXPECT_TRUE(session.Click("save.delete.Probe:Best") && session.Click("save.confirm"));
    EXPECT_TRUE(!engine.save.Has("Probe:Best") && !nlohmann::json::parse(Read(saveFile)).contains("Probe:Best"));
    // Una clave nueva que no es JSON no pide confirmar.
    EXPECT_TRUE(session.Click("save.new.key"));
    session.Type(L"Probe:Nombre");
    EXPECT_TRUE(session.Click("save.new.value"));
    session.Type(L"Ana");
    EXPECT_TRUE(session.Click("save.add"));
    EXPECT_FALSE(Visible(session, "save.confirm"));
    EXPECT_TRUE(session.Click("save.new.value"));
    for (int character = 0; character < 3; ++character) {
      session.Key(VK_BACK, sf::Keyboard::Scan::Backspace); // una pulsación por letra, sin repetición
    }
    session.Type(L"\"Ana\"");
    EXPECT_TRUE(session.Click("save.add") && session.Click("save.confirm"));
    EXPECT_TRUE(engine.save.Get("Probe:Nombre", std::string()) == "Ana");
    // Los slots se ven con su versión.
    EXPECT_TRUE(engine.save.WriteSlot("partida-1", 2, {{"turno", 3}}));
    session.Frames(70); // la carpeta se mira como mucho una vez por segundo
    EXPECT_TRUE(session.Click("save.slot.partida-1"));

    // Recursos muestra fallos y lo cargado.
    Show(session, "resources");
    EXPECT_TRUE(engine.resources.FetchTexture("no-existe.png") == nullptr);
    session.Frames(2);
    EXPECT_TRUE(Visible(session, "resources.failed.texture.no-existe.png"));
    const LoadedResources loaded = engine.resources.Loaded();
    EXPECT_FALSE(loaded.textures.empty()); // al menos el fondo de pausa y el cursor
    if (!loaded.textures.empty()) {
      EXPECT_TRUE(Visible(session, "resources.texture." + loaded.textures.front()));
    }

    // Rendimiento mide cada frame y se reinicia.
    Show(session, "performance");
    EXPECT_TRUE(Visible(session, "performance.frame") && Visible(session, "performance.game"));
    EXPECT_TRUE(app.EditorFrames().Count() > 50 && app.GameCost().Count() > 50);
    EXPECT_TRUE(app.EditorFrames().Percentile(0.95f) >= app.EditorFrames().Percentile(0.5f));
    EXPECT_TRUE(session.Click("performance.reset"));
    EXPECT_TRUE(app.EditorFrames().Count() <= static_cast<std::uint64_t>(CLICK_GAP + 8)); // solo los frames del propio clic

    // Vista muestra política, captura y diagnóstico.
    const RenderPolicy policy = engine.renderer.GetPolicy();
    EXPECT_TRUE(session.Click("play.view") && session.Click("play.view.effects"));
    EXPECT_TRUE(engine.renderer.GetPolicy().effects == !policy.effects);
    EXPECT_TRUE(session.Click("play.view.integer"));
    EXPECT_TRUE(engine.renderer.GetPolicy().integerScale == !policy.integerScale);
    engine.audio.SetGlobalVolume(0.f); // la prueba no suena
    EXPECT_TRUE(session.Click("play.view.screenshot"));
    std::vector<fs::path> shots;
    for (const fs::path &shot : Listing(run / "Content" / "Screenshots")) {
      if (!shotsBefore.contains(shot)) {
        shots.push_back(shot);
      }
    }
    EXPECT_TRUE(shots.size() == 1);
    {
      sf::Image image;
      const std::optional<PresentationSurface> surface = game->Surface();
      EXPECT_TRUE(!shots.empty() && image.loadFromFile(shots.front()) && surface && image.getSize() == surface->size); // la textura del juego, sin el editor
    }
    EXPECT_TRUE(session.Click("play.view") && session.Click("play.view.diagnostic"));
    EXPECT_TRUE(copied.size() == 1 && Contains(copied.back(), "Scene: Probe (playing)") && Contains(copied.back(), "Render policy: effects ") &&
                Contains(copied.back(), "Editor frame: p50 "));

    // Cambiar de escena repone su política de render.
    EXPECT_TRUE(session.Click("play.game") && session.Click("play.game.Menu"));
    EXPECT_TRUE(game->Scene() == "Menu" && engine.renderer.GetPolicy() == RenderPolicy{});
    EXPECT_TRUE(session.Click("play.game") && session.Click("play.game.Probe"));
    EXPECT_TRUE(game->Scene() == "Probe");

    // Ajustes rechaza lo inválido y guarda lo válido.
    const std::string configBefore = Read(config);
    EXPECT_TRUE(session.Click("menu.project") && session.Click("menu.project.settings"));
    EXPECT_TRUE(app.IsPanelOpen("project_settings") && Visible(session, "settings.globalVolume"));
    EXPECT_TRUE(session.Click("settings.globalVolume")); // el número elegido se sustituye al escribir
    session.Type(L"150");
    session.Frames(2);
    EXPECT_TRUE(Visible(session, "settings.issue.Content/Config.json: field 'globalVolume' must be between 0 and 100 (found 150); using the default value"));
    EXPECT_TRUE(session.Click("settings.save"));
    EXPECT_TRUE(Read(config) == configBefore && !Visible(session, "settings.saved"));
    EXPECT_TRUE(session.Click("settings.globalVolume"));
    session.Type(L"35");
    EXPECT_TRUE(session.Click("settings.save") && Visible(session, "settings.saved"));
    const std::string configAfter = Read(config);
    EXPECT_TRUE(Contains(configAfter, "\"globalVolume\": 35,") && EngineConfig::Parse(configAfter).issues.empty());
    EXPECT_NEAR(gConfig.globalVolume, 100.0, 0.001); // se aplica al volver a arrancar

    // Al cerrar ningún Save.json cambia solo.
    Show(session, "save");
    EXPECT_TRUE(session.Click("save.edit.Probe:Nombre") && session.Click("save.apply") && session.Click("save.cancel"));
    EXPECT_TRUE(session.Click("save.value"));
    session.Type(L"x");
    EXPECT_FALSE(engine.save.HasPendingChanges());
    const std::optional<std::string> beforeClose = ReadIfAny(saveFile);
    EXPECT_TRUE(session.Close());
    EXPECT_TRUE(ReadIfAny(saveFile) == beforeClose);
  }

  // Deja la carpeta del editor como estaba.
  std::error_code error;
  if (saveBefore) {
    std::ofstream(saveFile, std::ios::binary | std::ios::trunc) << *saveBefore;
  } else {
    fs::remove(saveFile, error);
  }
  if (!hadSlots) {
    fs::remove_all(run / "Content" / "Slots", error);
  }
  for (const fs::path &shot : Listing(run / "Content" / "Screenshots")) {
    if (!shotsBefore.contains(shot)) {
      fs::remove(shot, error);
    }
  }
  if (shotsBefore.empty()) {
    fs::remove(run / "Content" / "Screenshots", error);
  }
  EXPECT_TRUE(ReadIfAny(saveFile) == saveBefore);
  return TestSupport::Result();
}
