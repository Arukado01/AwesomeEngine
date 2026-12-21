// Veinte ciclos de escena sin que nada crezca.
#include "Core/Engine.h"
#include "Core/EngineConfig.h"
#include "Scene/ProjectRegistry.h"
#include "TestSupport.h"

#include <SFML/Audio/SoundBuffer.hpp>
#include <SFML/Graphics/RenderTexture.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "SceneCycles.h"

namespace {
  constexpr int WARM_UP = 2; // ciclos de calentamiento antes de medir
  constexpr int CYCLES = 20;
  bool leaky = false; // con fallo forzado no recoge al salir

  // Contadores de las llamadas del motor.
  struct Counters {
    int starts = 0;
    int updates = 0;
    int pauses = 0; // veces que el motor la puso en pausa
    int cleanups = 0;
  };
  Counters counters;

  // Lo que la escena crea y debe soltar.
  struct Belongings {
    std::optional<AudioGroup> audio;
    std::shared_ptr<sf::Sound> sound;
    std::unique_ptr<sf::RenderTexture> canvas;
    std::vector<char> notes; // memoria que solo se ve en el proceso

    void Drop() {
      sound.reset();
      audio.reset();
      canvas.reset();
      notes = {};
    }
  };
  std::vector<Belongings> forgotten; // lo que la variante de fallo forzado deja vivo

  // Un sonido corto y mudo, hecho en memoria.
  std::shared_ptr<sf::SoundBuffer> Tone() {
    const std::vector<std::int16_t> samples(4410, 0);
    return std::make_shared<sf::SoundBuffer>(samples.data(), samples.size(), 1, 44100, std::vector<sf::SoundChannel>{sf::SoundChannel::Mono});
  }

  // Escena de prueba que usa todos los servicios.
  class Busy final : public Scene {
  public:
    explicit Busy(EngineContext &context) : Scene(context) {}

    void Start() override {
      ++counters.starts;
      label_ = tgui::Label::create("busy");
      panel_ = tgui::Group::create();
      panel_->add(tgui::Button::create("inside"));
      ctx.gui.Add(label_);
      ctx.gui.Add(panel_);
      own_.audio.emplace(ctx.audio.CreateGroup());
      own_.sound = own_.audio->AddSound(Tone(), 0.f, true);
      if (own_.sound) {
        own_.audio->Play(*own_.sound);
      }
      own_.canvas = std::make_unique<sf::RenderTexture>(sf::Vector2u(64, 64));
      own_.notes.assign(1024 * 1024, 1); // se escribe entera para que el sistema la cuente
      ctx.animations.Create();
      ctx.particles.EmitBurst({100.f, 100.f}, 16, {{0.f, 0.f}, {0.f, 0.f}, {-10.f, -10.f}, {10.f, 10.f}, {0.f, 0.f}, 5.f, 5.f, 2, 2, sf::Color::White}, ctx.random);
      ctx.cursor.SetCaptured(true);
      ctx.cursor.SetVisible(false);
      ctx.cursor.SetSpeed(123.f);
      ctx.scenes.SetPolicy({.handlesClose = true});
      ctx.renderer.SetPolicy({.effects = false});
    }
    void Update() override { ++counters.updates; }
    void Render() const override {}
    void OnPause(bool paused) override {
      counters.pauses += paused ? 1 : 0;
      if (own_.audio) {
        own_.audio->SetPaused(paused);
      }
    }
    void OnCleanup() override {
      ++counters.cleanups;
      if (leaky) { // deja widgets, sonido, textura y memoria vivos
        forgotten.push_back(std::move(own_));
        own_.Drop(); // lo vivo ya pasó a la lista
        return;
      }
      ctx.gui.Remove(label_);
      ctx.gui.Remove(panel_);
      label_.reset();
      panel_.reset();
      own_.Drop();
    }

  private:
    tgui::Label::Ptr label_;
    tgui::Group::Ptr panel_;
    Belongings own_;
  };

  // Un ciclo de jugador, devuelve si cada paso ocurrió.
  bool Cycle(Engine &engine, SceneCycles::Host &host) {
    using namespace SceneCycles;
    EngineContext &ctx = engine.Context();
    const Counters before = counters;
    if (ctx.scenes.CurrentScene() != "Menu" || gConfig.games.empty()) {
      return false;
    }
    // Entra como el botón del menú.
    const bool asked = ctx.scenes.ChangeScene(gConfig.games.front().name);
    Frames(engine, 3);
    const bool entered = asked && ctx.scenes.CurrentScene() == "Busy" && counters.starts == before.starts + 1 && counters.updates > before.updates && ctx.cursor.IsCaptured() &&
                         host.confined;
    // R reinicia la escena.
    Key(engine, sf::Keyboard::Key::R, sf::Keyboard::Scan::R);
    Frames(engine, 3);
    const bool restarted = ctx.scenes.CurrentScene() == "Busy" && counters.cleanups == before.cleanups + 1 && counters.starts == before.starts + 2 && host.confined;
    // Sin foco se para y suelta el ratón.
    Focus(engine, host, false);
    const int stopped = counters.updates;
    Frames(engine, 2);
    const bool unfocused = counters.updates == stopped && counters.pauses == before.pauses + 1 && !host.confined && ctx.time.IsPaused();
    Focus(engine, host, true);
    Frames(engine, 2);
    const bool focused = counters.updates > stopped && host.confined && !ctx.time.IsPaused() && counters.starts == before.starts + 2;
    // Esc abre la pausa y la escena se para.
    Key(engine, sf::Keyboard::Key::Escape, sf::Keyboard::Scan::Escape);
    const int frozen = counters.updates;
    Frames(engine, 2);
    const bool paused = engine.IsPauseMenuOpen() && counters.updates == frozen && counters.pauses == before.pauses + 2 && !host.confined;
    // «Menu» recoge la escena y vuelve al menú.
    Click(engine, PauseButton(engine, host, OverlaySelection::Menu));
    Frames(engine, 3);
    const bool back = ctx.scenes.CurrentScene() == "Menu" && !engine.IsPauseMenuOpen() && counters.cleanups == before.cleanups + 2;
    if (!(entered && restarted && unfocused && focused && paused && back)) {
      std::printf("  cycle: entered %d, restarted %d, unfocused %d, focused %d, paused %d, back %d (now in '%s')\n", entered, restarted, unfocused, focused, paused, back,
                  ctx.scenes.CurrentScene().c_str());
    }
    return entered && restarted && unfocused && focused && paused && back;
  }

  bool Mentions(const std::vector<std::string> &problems, std::string_view what) {
    return std::ranges::any_of(problems, [what](const std::string &problem) { return problem.starts_with(what); });
  }
} // namespace

// Registro falso con la escena de prueba.
namespace GeneratedProjects {
  void RegisterScenes(SceneFactory::Scenes &scenes, EngineContext &context) { AddScene(scenes, "Busy", std::make_unique<Busy>(context)); }
  std::span<const CatalogReference> CatalogReferences() { return {}; }
  void AppendMenuEntries(std::vector<GameEntry> &games) { games.push_back({"Busy", "Busy", ""}); }
} // namespace GeneratedProjects

int main() {
  leaky = std::getenv("AE_TEST_FORCE_FAIL") != nullptr; // en la negativa la escena deja restos
  bool seen = false; // en la negativa la medida vio la fuga
  const SceneCycles::HiddenWindow hidden;
  EXPECT_TRUE(hidden.Handle() != nullptr);
  if (hidden.Handle() == nullptr) {
    return TestSupport::Result();
  }
  {
    sf::RenderWindow window(hidden.Handle());
    SceneCycles::Host host(window);
    Engine engine(&host);
    EngineContext &ctx = engine.Context();
    SceneCycles::UseQuietInput(engine);
    SceneCycles::Frames(engine, 3); // el primer frame entra en el menú
    EXPECT_TRUE(ctx.scenes.CurrentScene() == "Menu" && gConfig.games.size() == 1 && gConfig.games.front().name == "Busy");
    {
      const SceneCycles::Probe probe(engine, window, host);
      int failed = 0;
      for (int cycle = 0; cycle < WARM_UP; ++cycle) {
        failed += Cycle(engine, host) ? 0 : 1;
      }
      std::vector<SceneCycles::Sample> samples;
      for (int cycle = 0; cycle < CYCLES; ++cycle) {
        failed += Cycle(engine, host) ? 0 : 1;
        samples.push_back(probe.Measure());
      }
      EXPECT_TRUE(failed == 0 && counters.starts == 2 * (WARM_UP + CYCLES) && counters.cleanups == 2 * (WARM_UP + CYCLES));
      std::printf("first: %s\n", SceneCycles::Describe(samples.front()).c_str());
      std::printf("last:  %s\n", SceneCycles::Describe(samples.back()).c_str());
      std::printf("private KB after each cycle: %s\n", SceneCycles::PrivateSeries(samples).c_str());
      const std::vector<std::string> problems = SceneCycles::Problems(samples);
      for (const std::string &problem : problems) {
        std::printf("  %s\n", problem.c_str());
      }
      if (leaky) {
        seen = Mentions(problems, "widgets") && Mentions(problems, "audio groups") && Mentions(problems, "audio sources") && Mentions(problems, "GL textures") &&
               Mentions(problems, "private memory");
      } else {
        EXPECT_TRUE(problems.empty());
        // En el menú no queda nada de la escena.
        const SceneCycles::Sample &last = samples.back();
        EXPECT_TRUE(last.audioGroups == 0 && last.audioSources == 0 && last.particles == 0 && last.animations == 0);
        EXPECT_TRUE(!last.captured && !last.confined && !last.pauseOpen && !last.timePaused && !last.inputPaused);
        EXPECT_TRUE(last.policy == ScenePolicy() && last.render == RenderPolicy() && last.cursorVisible && last.cursorSpeed == gConfig.cursorSpeed);
      }
      EXPECT_TRUE(!ctx.save.HasPendingChanges()); // ningún ciclo deja nada por guardar
    }
    forgotten.clear(); // lo que quedó vivo se suelta antes que el motor
  }
  EXPECT_FALSE(hidden.Shown());
  if (leaky) { // la negativa solo falla si la medida ve la fuga
    std::printf(seen ? "the leftovers were seen\n" : "the leftovers were NOT seen\n");
    return seen ? 1 : 0;
  }
  return TestSupport::Result();
}
