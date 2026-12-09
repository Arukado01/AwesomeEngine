// La interfaz extendida (R67): con RenderPolicy::extendInterface, TGUI ocupa el diseño extendido de la escena y los diálogos del motor se centran en él.
#include "Core/DisplayPrompt.h"
#include "Core/Engine.h"
#include "Core/EngineConfig.h"
#include "Core/Overlay.h"
#include "Graphics/ViewFit.h"
#include "Scene/ProjectRegistry.h"
#include "TestSupport.h"

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/RenderTexture.hpp>

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {
  const sf::Color SCENE_COLOR(200, 120, 40); // lo que pinta la escena de prueba en todo su diseño: el oscurecido de un diálogo se nota en él
  const std::array<sf::Vector2u, 4> SIZES{{{1600, 900}, {2560, 1080}, {1280, 1024}, {800, 600}}}; // la de diseño, 21:9, 5:4 y 4:3
  tgui::Label::Ptr probe; // un widget de la escena: por él se llega a la GUI del motor

  // La escena de prueba: pinta su diseño entero de un color y deja un widget en la GUI.
  class InterfaceProbe final : public Scene {
  public:
    explicit InterfaceProbe(EngineContext &context) : Scene(context) {}
    void Start() override {
      probe = tgui::Label::create();
      ctx.gui.Add(probe);
    }
    void Update() override {}
    void Render() const override {
      sf::RectangleShape back(ctx.renderer.GetDesignSize());
      back.setFillColor(SCENE_COLOR);
      ctx.renderer.Draw(back);
    }
    void OnCleanup() override { ctx.gui.Remove(probe); }
  };

  // El anfitrión: una ventana oculta y el juego compuesto en una textura del tamaño de la ventana que se imita, con el foco y sin el cursor del motor.
  class HiddenHost final : public EngineHost {
  public:
    explicit HiddenHost(sf::RenderWindow &window) : window_(window) {}
    sf::Vector2u size{1600, 900}; // la superficie: cambiarla es redimensionar la ventana del juego
    sf::RenderWindow *Window() override { return &window_; }
    std::string FirstScene() const override { return "InterfaceProbe"; }
    PresentTarget Target() const override { return PresentTarget::Texture; }
    std::optional<PresentationSurface> Surface(sf::Vector2u) const override { return PresentationSurface{{0, 0}, size}; }
    bool GameHasFocus(bool) const override { return true; }
    bool DrawEngineCursor() const override { return false; }
    bool ConfineMouse(bool) override { return true; } // la prueba nunca encierra el ratón de verdad

  private:
    sf::RenderWindow &window_;
  };

  // Destino sin OpenGL: convierte entre píxeles y coordenadas solo con su tamaño, como la textura en que compone el motor.
  class SizedTarget final : public sf::RenderTarget {
  public:
    explicit SizedTarget(sf::Vector2u size) : size_(size) {}
    sf::Vector2u getSize() const override { return size_; }

  private:
    sf::Vector2u size_;
  };

  bool Near(sf::Vector2f a, sf::Vector2f b, float tolerance = 0.05f) {
    return std::abs(a.x - b.x) <= tolerance && std::abs(a.y - b.y) <= tolerance;
  }

  bool SameView(const sf::View &a, const sf::View &b) {
    return a.getViewport() == b.getViewport() && Near(a.getCenter(), b.getCenter(), 0.001f) && Near(a.getSize(), b.getSize(), 0.001f);
  }

  std::string Name(sf::Vector2u size) {
    return std::to_string(size.x) + "x" + std::to_string(size.y);
  }

  // Un recuadro de un diálogo puesto en proporción del diseño, como lo ponen sus porcentajes, con el contenido centrado en una interfaz de ese tamaño.
  sf::FloatRect Expected(sf::Vector2f ui, sf::Vector2f position, sf::Vector2f size) {
    const sf::Vector2f base(gConfig.windowSize), content = (ui - base) * 0.5f;
    return {content + position.componentWiseMul(base), size.componentWiseMul(base)};
  }

  // Un diálogo del motor como lo deja en la raíz de la GUI: su grupo, el fondo que oscurece y el contenido de la tarjeta.
  struct Dialog {
    tgui::Widget::Ptr background;
    tgui::Group::Ptr content;
  };

  std::optional<Dialog> DialogOf(const tgui::Widget::Ptr &widget) {
    const auto group = std::dynamic_pointer_cast<tgui::Group>(widget);
    if (!group || group->getWidgets().size() < 2) {
      return std::nullopt;
    }
    const auto content = std::dynamic_pointer_cast<tgui::Group>(group->getWidgets()[1]);
    if (!content || content->getWidgets().empty()) {
      return std::nullopt;
    }
    return Dialog{group->getWidgets()[0], content};
  }

  // Un widget del contenido donde lo ponen sus porcentajes del diseño, en el centro de la interfaz; y el fondo del diálogo, en toda ella.
  bool Placed(const Dialog &dialog, std::size_t index, sf::Vector2f ui, sf::Vector2f position, sf::Vector2f size, const char *what) {
    if (index >= dialog.content->getWidgets().size()) {
      return false;
    }
    const tgui::Widget::Ptr widget = dialog.content->getWidgets()[index];
    const tgui::Vector2f at = widget->getAbsolutePosition(), extent = widget->getSize(), back = dialog.background->getSize();
    const sf::FloatRect wanted = Expected(ui, position, size);
    const bool placed = Near({at.x, at.y}, wanted.position) && Near({extent.x, extent.y}, wanted.size) && Near({back.x, back.y}, ui);
    if (!placed) {
      std::printf("  %s in a %.1f x %.1f interface: at %.1f,%.1f size %.1f x %.1f (wanted %.1f,%.1f size %.1f x %.1f), background %.1f x %.1f\n", what, ui.x, ui.y, at.x,
                  at.y, extent.x, extent.y, wanted.position.x, wanted.position.y, wanted.size.x, wanted.size.y, back.x, back.y);
    }
    return placed;
  }

  // Las cuatro esquinas y el medio de cada borde de un recuadro de la imagen, con el color del oscurecido: el fondo del diálogo llega a los bordes, sin esquinas redondeadas.
  bool DimmedToEdges(const sf::Image &image, sf::IntRect area, sf::Color dim, const char *what) {
    const sf::Vector2i from = area.position, to = area.position + area.size - sf::Vector2i(1, 1), middle = area.position + area.size / 2;
    bool dimmed = true;
    for (const sf::Vector2i point : {from, sf::Vector2i(to.x, from.y), sf::Vector2i(from.x, to.y), to, sf::Vector2i(middle.x, from.y), sf::Vector2i(middle.x, to.y),
                                     sf::Vector2i(from.x, middle.y), sf::Vector2i(to.x, middle.y)}) {
      const sf::Color shown = image.getPixel(sf::Vector2u(point));
      if (shown != dim) {
        std::printf("  %s: %d,%d is %u,%u,%u, not dimmed like %u,%u,%u\n", what, point.x, point.y, shown.r, shown.g, shown.b, dim.r, dim.g, dim.b);
        dimmed = false;
      }
    }
    return dimmed;
  }

  // Una ventana hija de la que nunca se muestra: SFML la adopta sin enseñarla, así nada aparece ni roba el foco.
  HWND HiddenChild(HWND parent, sf::Vector2u size) {
    return CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, static_cast<int>(size.x), static_cast<int>(size.y), parent, nullptr,
                           GetModuleHandleW(nullptr), nullptr);
  }

  // Los dos diálogos solos, en una GUI del tamaño de una interfaz: el fondo la cubre de borde a borde y la tarjeta y sus botones quedan en el centro, con su tamaño de diseño.
  void TestDialogsAlone(HWND parent, sf::Vector2u ui) {
    std::printf("dialogs in a %s interface\n", Name(ui).c_str());
    HWND child = HiddenChild(parent, ui);
    EXPECT_TRUE(child != nullptr);
    if (child == nullptr) {
      return;
    }
    {
      sf::RenderWindow window(child);
      sf::RenderTexture canvas(ui); // donde se pinta cada diálogo para mirar sus píxeles: dura más que la GUI que dibuja en ella
      GuiManager gui(window, false);
      Overlay overlay(gui);
      DisplayPrompt prompt(gui);
      overlay.SetVisible(true);
      prompt.SetVisible(true);
      const tgui::Label::Ptr marker = tgui::Label::create();
      gui.Add(marker);
      const tgui::BackendGui *backend = marker->getParentGui();
      EXPECT_TRUE(backend != nullptr);
      if (backend != nullptr) {
        const std::vector<tgui::Widget::Ptr> &widgets = backend->getContainer()->getWidgets(); // la pausa, la pregunta de pantalla y la marca, en ese orden
        const std::optional<Dialog> pause = widgets.size() >= 2 ? DialogOf(widgets[0]) : std::nullopt, question = widgets.size() >= 2 ? DialogOf(widgets[1]) : std::nullopt;
        EXPECT_TRUE(pause && question);
        const sf::Vector2f extent(window.getSize());
        if (pause && question) {
          EXPECT_TRUE(Placed(*pause, 0, extent, {0.30f, 0.18f}, {0.40f, 0.64f}, "pause card"));
          EXPECT_TRUE(Placed(*pause, 2, extent, {0.33f, 0.33f}, {0.34f, 0.10f}, "pause Resume button"));
          EXPECT_TRUE(Placed(*question, 0, extent, {0.20f, 0.30f}, {0.60f, 0.40f}, "display prompt card"));
          EXPECT_TRUE(Placed(*question, 4, extent, {0.24f, 0.58f}, {0.24f, 0.09f}, "display prompt Keep button"));
        }
      }
      // Cada diálogo solo, pintado por la GUI en una textura del tamaño de la interfaz sobre el color de la escena: su fondo la oscurece de borde a borde.
      tgui::Gui *drawn = dynamic_cast<tgui::Gui *>(marker->getParentGui());
      EXPECT_TRUE(drawn != nullptr);
      if (drawn != nullptr) {
        drawn->setTarget(canvas);
        for (const bool pausing : {true, false}) {
          overlay.SetVisible(pausing);
          prompt.SetVisible(!pausing);
          canvas.clear(SCENE_COLOR);
          drawn->draw();
          canvas.display();
          const sf::Image image = canvas.getTexture().copyToImage();
          const sf::Color dim = image.getPixel({ui.x / 10, ui.y / 2}); // a la izquierda de las dos tarjetas
          EXPECT_TRUE(dim != SCENE_COLOR && DimmedToEdges(image, sf::IntRect({0, 0}, sf::Vector2i(ui)), dim, pausing ? "pause dim alone" : "display prompt dim alone"));
        }
      }
      gui.Remove(marker);
    }
    DestroyWindow(child);
  }

  // Un frame del motor, como su bucle: los eventos que entrega el anfitrión, la lógica y la composición en la textura.
  void Frame(Engine &engine, std::span<const sf::Event> events = {}) {
    engine.ProcessEvents(events);
    engine.Update();
    engine.Compose();
  }

  sf::Event Escape() {
    sf::Event::KeyPressed key{};
    key.code = sf::Keyboard::Key::Escape;
    key.scancode = sf::Keyboard::Scan::Escape;
    return key;
  }

  // Un clic izquierdo en ese píxel de la textura, que con la superficie en la esquina es el de la ventana.
  std::array<sf::Event, 3> Click(sf::Vector2i at) {
    return {sf::Event(sf::Event::MouseMoved{at}), sf::Event(sf::Event::MouseButtonPressed{sf::Mouse::Button::Left, at}),
            sf::Event(sf::Event::MouseButtonReleased{sf::Mouse::Button::Left, at})};
  }

  // Un Engine de verdad en cada tamaño: la vista de la interfaz, la que aplica TGUI, la pausa en su sitio, lo que oscurece y el clic en su botón.
  void TestEngine(HWND parent, bool extendInterface) {
    std::printf("engine with extendInterface %s\n", extendInterface ? "on" : "off");
    HWND child = HiddenChild(parent, {320, 240});
    EXPECT_TRUE(child != nullptr);
    if (child == nullptr) {
      return;
    }
    {
      sf::RenderWindow window(child);
      HiddenHost host(window);
      Engine engine(&host);
      EngineContext &ctx = engine.Context();
      Frame(engine); // el primer frame entra en la escena; su política, la que pide la prueba
      ctx.renderer.SetPolicy({.effects = false, .extend = true, .extendInterface = extendInterface});
      const sf::Vector2f base(gConfig.windowSize);
      const sf::Event escape = Escape();
      for (const sf::Vector2u size : SIZES) {
        std::printf("  %s\n", Name(size).c_str());
        host.size = size;
        Frame(engine);
        // La vista de la interfaz: con la bandera, la extendida de la escena; sin ella, la de siempre, con bandas.
        const sf::View ui = ctx.renderer.GetInterfaceFitView(size);
        EXPECT_TRUE(SameView(ui, extendInterface ? FitDesignView(base, size, false, true) : FitDesignView(base, size, false)));
        // Con la bandera, TGUI y el cursor del motor usan la misma vista; TGUI aplica la de la interfaz a la textura.
        const sf::View gui = ctx.renderer.GetInterfacePresentationView(window.getSize()), cursor = ctx.renderer.GetPresentationView(window.getSize());
        EXPECT_TRUE(!extendInterface || SameView(gui, cursor));
        const tgui::BackendGui *backend = probe ? probe->getParentGui() : nullptr;
        EXPECT_TRUE(backend != nullptr);
        if (backend == nullptr) {
          continue;
        }
        const tgui::FloatRect view = backend->getView().getRect(), port = backend->getViewport().getRect();
        const sf::FloatRect wantedPort = ui.getViewport();
        const sf::Vector2f pixels(size);
        EXPECT_TRUE(Near({view.width, view.height}, ui.getSize()) && Near({port.left, port.top}, wantedPort.position.componentWiseMul(pixels), 0.5f) &&
                    Near({port.width, port.height}, wantedPort.size.componentWiseMul(pixels), 0.5f));
        // La pausa del motor: la tarjeta en el centro de la interfaz, con su tamaño de diseño.
        Frame(engine, std::span(&escape, 1));
        EXPECT_TRUE(engine.IsPauseMenuOpen());
        Frame(engine);
        const std::vector<tgui::Widget::Ptr> &widgets = backend->getContainer()->getWidgets(); // la pausa del motor es lo primero que hay en la GUI
        const std::optional<Dialog> pause = widgets.empty() ? std::nullopt : DialogOf(widgets.front());
        EXPECT_TRUE(pause && Placed(*pause, 0, ui.getSize(), {0.30f, 0.18f}, {0.40f, 0.64f}, "pause card"));
        // En la imagen: oscurece toda la interfaz y solo ella; la tarjeta empieza y acaba donde dicen sus porcentajes.
        const sf::Image image = engine.SurfaceTexture().getTexture().copyToImage();
        const SizedTarget target(size);
        const sf::FloatRect card = Expected(ui.getSize(), {0.30f, 0.18f}, {0.40f, 0.64f});
        const sf::Vector2i left = target.mapCoordsToPixel({card.position.x, card.getCenter().y}, ui), right = target.mapCoordsToPixel({card.position.x + card.size.x, card.getCenter().y}, ui);
        const sf::Vector2i reference = target.mapCoordsToPixel(Expected(ui.getSize(), {0.10f, 0.50f}, {}).position, ui); // fuera de la tarjeta, dentro de la interfaz
        const sf::Color dim = image.getPixel(sf::Vector2u(reference));
        EXPECT_TRUE(dim != SCENE_COLOR && image.getPixel(sf::Vector2u(left - sf::Vector2i(3, 0))) == dim && image.getPixel(sf::Vector2u(left + sf::Vector2i(6, 0))) != dim &&
                    image.getPixel(sf::Vector2u(right + sf::Vector2i(3, 0))) == dim && image.getPixel(sf::Vector2u(right - sf::Vector2i(6, 0))) != dim);
        // La interfaz en píxeles, redondeada como SFML aplica un viewport: con la bandera, la ventana entera; sin ella, su banda.
        const sf::IntRect area({static_cast<int>(0.5f + pixels.x * wantedPort.position.x), static_cast<int>(0.5f + pixels.y * wantedPort.position.y)},
                               {static_cast<int>(0.5f + pixels.x * wantedPort.size.x), static_cast<int>(0.5f + pixels.y * wantedPort.size.y)});
        // Sus cuatro esquinas y el medio de cada borde, oscurecidos: el fondo llega a los bordes, sin las esquinas redondeadas del tema.
        EXPECT_TRUE(DimmedToEdges(image, area, dim, extendInterface ? "pause dim at the window edges" : "pause dim at the interface edges"));
        // Las esquinas de la ventana: oscurecidas si son de la interfaz y, sin la bandera y fuera de su banda, del color de la escena.
        for (const sf::Vector2u corner : {sf::Vector2u(0, 0), sf::Vector2u(size.x - 1, 0), sf::Vector2u(0, size.y - 1), sf::Vector2u(size.x - 1, size.y - 1)}) {
          const bool inside = area.contains(sf::Vector2i(corner));
          const sf::Color shown = image.getPixel(corner);
          EXPECT_TRUE(inside ? shown == dim : shown == SCENE_COLOR);
          EXPECT_TRUE(!extendInterface || inside); // con la bandera, toda la ventana es interfaz
          if (inside ? shown != dim : shown != SCENE_COLOR) {
            std::printf("  corner %u,%u is %u,%u,%u (dimmed %u,%u,%u)\n", corner.x, corner.y, shown.r, shown.g, shown.b, dim.r, dim.g, dim.b);
          }
        }
        // El ratón: un clic en el centro de «Resume», donde lo ponen sus porcentajes, cierra la pausa.
        const sf::Vector2i resume = target.mapCoordsToPixel(Expected(ui.getSize(), {0.33f, 0.33f}, {0.34f, 0.10f}).getCenter(), ui);
        const std::array<sf::Event, 3> click = Click(resume);
        Frame(engine, click);
        EXPECT_TRUE(!engine.IsPauseMenuOpen());
        if (engine.IsPauseMenuOpen()) {
          std::printf("  the click at %d,%d did not press Resume\n", resume.x, resume.y);
          Frame(engine, std::span(&escape, 1));
        }
      }
      probe.reset(); // la letra de un widget no puede sobrevivir a TGUI: se suelta antes que el motor
    }
    DestroyWindow(child);
  }
} // namespace

// El registro que generaría ae-project: solo la escena de prueba, sin botón en el menú ni catálogo de personajes.
namespace GeneratedProjects {
  void RegisterScenes(SceneFactory::Scenes &scenes, EngineContext &context) { AddScene(scenes, "InterfaceProbe", std::make_unique<InterfaceProbe>(context)); }
  std::span<const CatalogReference> CatalogReferences() { return {}; }
  void AppendMenuEntries(std::vector<GameEntry> &) {}
} // namespace GeneratedProjects

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false); // la prueba negativa comprueba que un fallo se ve
  }
  EXPECT_TRUE(gConfig.windowSize == sf::Vector2f(1600.f, 900.f)); // el Config.json de la prueba: el diseño del que salen las cuentas
  HWND parent = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"ae-ui-dialogs", WS_POPUP, 0, 0, 320, 240, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
  EXPECT_TRUE(parent != nullptr);
  if (parent == nullptr) {
    return TestSupport::Result();
  }
  // 1. Los diálogos solos: en la interfaz de diseño, en una extendida a lo ancho (21:9) y en una a lo alto (5:4).
  for (const sf::Vector2u ui : {sf::Vector2u(1600, 900), sf::Vector2u(2133, 900), sf::Vector2u(1600, 1280)}) {
    TestDialogsAlone(parent, ui);
  }
  // 2. El motor entero, con la interfaz extendida y sin ella: lo de siempre no cambia.
  TestEngine(parent, true);
  TestEngine(parent, false);
  DestroyWindow(parent);
  return TestSupport::Result();
}
