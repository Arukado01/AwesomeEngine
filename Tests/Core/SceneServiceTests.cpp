// Gancho de servicio de sesión (7B; Docs 03 «Tiempo y LAN» y 07 «Contrato temporal»): un Engine de verdad llama a OnService en cada Update.
// Lo hace también sin foco, con la pausa abierta y con la reproducción en pausa o detenida; GetRealDeltaTime da segundos reales.
// La ventana es hija de otra que nunca se muestra: SFML enseña la ventana que adopta, así no aparece nada ni se roba el foco.
#include "Core/Engine.h"
#include "Scene/ProjectRegistry.h"
#include "TestSupport.h"

#include <chrono>
#include <cstdlib>
#include <memory>
#include <span>
#include <string>
#include <thread>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {
  // Lo que la escena de prueba cuenta de cada llamada del motor.
  struct Counters {
    int start = 0;
    int update = 0;
    int service = 0;
    int cleanup = 0;
    float lastRealDelta = -1.f; // GetRealDeltaTime visto desde OnService
  };
  Counters counters;

  class ServiceProbe : public Scene {
  public:
    explicit ServiceProbe(EngineContext &context) : Scene(context) {}
    void Start() override { ++counters.start; }
    void Update() override { ++counters.update; }
    void Render() const override {}
    void OnCleanup() override { ++counters.cleanup; }
    void OnService() override {
      ++counters.service;
      counters.lastRealDelta = ctx.time.GetRealDeltaTime();
    }
  };

  // Anfitrión con la ventana oculta y un foco de juego que decide la prueba.
  class HiddenHost : public EngineHost {
  public:
    explicit HiddenHost(sf::RenderWindow &window) : window_(window) {}
    sf::RenderWindow *Window() override { return &window_; }
    std::string FirstScene() const override { return "ServiceProbe"; }
    bool GameHasFocus(bool) const override { return focus; }
    bool focus = true; // foco de juego que declara el anfitrión

  private:
    sf::RenderWindow &window_;
  };

  // Llamadas que hizo una tanda de Update: de servicio y de escena.
  struct Calls {
    int service = 0;
    int update = 0;
  };

  Calls Run(Engine &engine, int frames) {
    const Counters before = counters;
    for (int i = 0; i < frames; ++i) {
      engine.Update();
    }
    return {counters.service - before.service, counters.update - before.update};
  }

  sf::Event Escape() {
    sf::Event::KeyPressed key{};
    key.code = sf::Keyboard::Key::Escape;
    key.scancode = sf::Keyboard::Scan::Escape;
    return key;
  }
} // namespace

// El registro que generaría ae-project: solo la escena de prueba, sin botón en el menú ni catálogo de personajes.
namespace GeneratedProjects {
  void RegisterScenes(SceneFactory::Scenes &scenes, EngineContext &context) { AddScene(scenes, "ServiceProbe", std::make_unique<ServiceProbe>(context)); }
  std::span<const CatalogReference> CatalogReferences() { return {}; }
  void AppendMenuEntries(std::vector<GameEntry> &) {}
} // namespace GeneratedProjects

int main() {
  using namespace std::chrono_literals;
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }

  const HINSTANCE instance = GetModuleHandleW(nullptr);
  HWND parent = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"ae-scene-service", WS_POPUP, 0, 0, 320, 240, nullptr, nullptr, instance, nullptr);
  HWND child = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, 320, 240, parent, nullptr, instance, nullptr);
  EXPECT_TRUE(parent != nullptr && child != nullptr);
  if (parent == nullptr || child == nullptr) {
    return TestSupport::Result();
  }
  {
    sf::RenderWindow window(child);
    HiddenHost host(window);
    Engine engine(&host);
    const sf::Event escape = Escape();

    // Sin escena todavía (la pone el primer frame de eventos): Update no llama a nadie.
    EXPECT_TRUE(Run(engine, 1).service == 0 && counters.start == 0);
    engine.ProcessEvents({});
    EXPECT_TRUE(counters.start == 1);

    // 1. Jugando con foco: un servicio y un Update de escena por iteración.
    Calls calls = Run(engine, 3);
    EXPECT_TRUE(calls.service == 3 && calls.update == 3);

    // 2. Sin foco de juego la escena se para y el servicio sigue; al volver el foco, las dos cosas.
    host.focus = false;
    engine.ProcessEvents({});
    calls = Run(engine, 2);
    EXPECT_TRUE(calls.service == 2 && calls.update == 0);
    host.focus = true;
    engine.ProcessEvents({});
    calls = Run(engine, 1);
    EXPECT_TRUE(calls.service == 1 && calls.update == 1);

    // 3. Con la pausa del motor abierta (Esc) tampoco se salta el servicio.
    engine.ProcessEvents(std::span(&escape, 1));
    EXPECT_TRUE(engine.IsPauseMenuOpen());
    calls = Run(engine, 2);
    EXPECT_TRUE(calls.service == 2 && calls.update == 0);
    engine.ProcessEvents(std::span(&escape, 1));
    EXPECT_FALSE(engine.IsPauseMenuOpen());

    // 4. Reproducción en pausa: el servicio sigue; un paso pedido da un solo Update de escena.
    engine.Pause();
    calls = Run(engine, 2);
    EXPECT_TRUE(calls.service == 2 && calls.update == 0);
    engine.Step();
    calls = Run(engine, 2);
    EXPECT_TRUE(calls.service == 2 && calls.update == 1);
    engine.Play();
    calls = Run(engine, 1);
    EXPECT_TRUE(calls.service == 1 && calls.update == 1);

    // 5. Detenida: se vuelve a la escena inicial del proyecto (aquí la de prueba, por su Config.json) y nada avanza hasta jugar.
    engine.Stop();
    calls = Run(engine, 2);
    EXPECT_TRUE(calls.service == 2 && calls.update == 0);
    engine.ProcessEvents({});
    EXPECT_TRUE(counters.cleanup == 1 && counters.start == 2);
    calls = Run(engine, 1);
    EXPECT_TRUE(calls.service == 1 && calls.update == 0);
    engine.Play();
    calls = Run(engine, 1);
    EXPECT_TRUE(calls.service == 1 && calls.update == 1);

    // 6. Tiempo real del servicio: segundos de verdad, acotados a 1, sin importar la pausa ni los pasos.
    std::this_thread::sleep_for(50ms);
    Run(engine, 1);
    EXPECT_TRUE(counters.lastRealDelta >= 0.04f && counters.lastRealDelta < 1.f);
    engine.Pause();
    std::this_thread::sleep_for(1200ms);
    Run(engine, 1);
    EXPECT_TRUE(counters.lastRealDelta == 1.f && engine.Context().time.GetRealDeltaTime() == 1.f);
    engine.Step();
    std::this_thread::sleep_for(20ms);
    Run(engine, 1);
    EXPECT_NEAR(engine.Context().time.GetDeltaTime(), 1.f / 60.f, 1e-4); // el paso fija el delta de juego
    EXPECT_TRUE(counters.lastRealDelta >= 0.015f && counters.lastRealDelta < 1.f); // el real sigue siendo el medido
    engine.Play();
  }
  // Nada llegó a verse: ni la ventana oculta ni la hija que adoptó SFML.
  EXPECT_FALSE(IsWindowVisible(parent));
  EXPECT_FALSE(IsWindowVisible(child));
  DestroyWindow(child);
  DestroyWindow(parent);
  return TestSupport::Result();
}
