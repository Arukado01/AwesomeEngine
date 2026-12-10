// OnService se llama en cada Update, haya foco o no.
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
  // Contadores de las llamadas del motor.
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

  // Anfitrión oculto con foco controlado por la prueba.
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

  // Llamadas de servicio y de escena en una tanda.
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

// Registro falso con solo la escena de prueba.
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

    // Sin escena todavía, Update no llama a nadie.
    EXPECT_TRUE(Run(engine, 1).service == 0 && counters.start == 0);
    engine.ProcessEvents({});
    EXPECT_TRUE(counters.start == 1);

    // Con foco, un servicio y un Update por iteración.
    Calls calls = Run(engine, 3);
    EXPECT_TRUE(calls.service == 3 && calls.update == 3);

    // Sin foco sigue el servicio y la escena se para.
    host.focus = false;
    engine.ProcessEvents({});
    calls = Run(engine, 2);
    EXPECT_TRUE(calls.service == 2 && calls.update == 0);
    host.focus = true;
    engine.ProcessEvents({});
    calls = Run(engine, 1);
    EXPECT_TRUE(calls.service == 1 && calls.update == 1);

    // Con la pausa abierta sigue el servicio.
    engine.ProcessEvents(std::span(&escape, 1));
    EXPECT_TRUE(engine.IsPauseMenuOpen());
    calls = Run(engine, 2);
    EXPECT_TRUE(calls.service == 2 && calls.update == 0);
    engine.ProcessEvents(std::span(&escape, 1));
    EXPECT_FALSE(engine.IsPauseMenuOpen());

    // En pausa sigue el servicio y un paso da un Update.
    engine.Pause();
    calls = Run(engine, 2);
    EXPECT_TRUE(calls.service == 2 && calls.update == 0);
    engine.Step();
    calls = Run(engine, 2);
    EXPECT_TRUE(calls.service == 2 && calls.update == 1);
    engine.Play();
    calls = Run(engine, 1);
    EXPECT_TRUE(calls.service == 1 && calls.update == 1);

    // Detenida vuelve a la escena inicial y espera.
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

    // El servicio recibe segundos reales acotados a 1.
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
  // No se llegó a ver ninguna ventana.
  EXPECT_FALSE(IsWindowVisible(parent));
  EXPECT_FALSE(IsWindowVisible(child));
  DestroyWindow(child);
  DestroyWindow(parent);
  return TestSupport::Result();
}
