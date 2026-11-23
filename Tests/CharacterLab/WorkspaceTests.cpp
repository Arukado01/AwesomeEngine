// El espacio de trabajo «Personajes» en el editor (5B.1, R34), con una raíz real de ae-project y su catálogo de prueba.
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/Strings.h"
#include "CharacterLab/Workbench.h"
#include "CharacterLab/Workspace.h"
#include "Editor/EditorApp.h"
#include "EditorSession.h"
#include "ProjectGenerator/Text.h"
#include "RootFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <SFML/Graphics/Image.hpp>

#include <nlohmann/json.hpp>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>

namespace {
  using namespace EditorTest;
  using AeEditor::Workspace;

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES; // Tests/Fixtures/Characters: A, B y Common, cada uno con la forma de Content/

  // Ventana > Espacio de trabajo > el pedido, con clics como los de una persona.
  bool ToWorkspace(Session &session, const std::string &id) {
    return session.Click("menu.window") && session.Click("menu.window.workspace") && session.Click("menu.window.workspace." + id);
  }

  // Solo el color: el alfa del búfer de la ventana no dice nada del dibujo.
  bool Is(const sf::Color &color, std::uint8_t r, std::uint8_t g, std::uint8_t b) { return color.r == r && color.g == g && color.b == b; }

  bool Checker(const sf::Color &color) { return Is(color, 204, 204, 204) || Is(color, 153, 153, 153); }

  // Color con el que se ve el píxel (x, y) del dibujo en la ventana del editor, leído de una captura de la principal.
  sf::Color Shown(Session &session, const fs::path &captures, const std::string &name, int width, int x, int y) {
    session.Capture(name);
    sf::Image shot;
    const std::optional<AeEditor::UiRect> image = session.App().Probe().Find("characterlab.canvas.image");
    if (!image || !shot.loadFromFile(captures / (name + ".png"))) {
      std::fprintf(stderr, "sin captura del lienzo: %s\n", name.c_str());
      return sf::Color::Transparent;
    }
    const float zoom = (image->max.x - image->min.x) / static_cast<float>(width);
    const ImVec2 origin = session.Origin();
    const float px = image->min.x - origin.x + (static_cast<float>(x) + 0.5f) * zoom;
    const float py = image->min.y - origin.y + (static_cast<float>(y) + 0.5f) * zoom;
    if (px < 0.f || py < 0.f || px >= static_cast<float>(shot.getSize().x) || py >= static_cast<float>(shot.getSize().y)) {
      return sf::Color::Transparent;
    }
    return shot.getPixel(sf::Vector2u(static_cast<unsigned>(px), static_cast<unsigned>(py)));
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // una comprobación interna fallida termina la prueba sin abrir un diálogo
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

  // Raíz con un juego que declara el catálogo fixture-a@1.0.0 (character-2d habilitada, como pide validate).
  const TestSupport::TempWorkspace workspace("ae_characterlab_workspace");
  const fs::path root = workspace.Root() / "Taller";
  EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", "Isla", "--profile", "minimal@1", "--enable", "character-2d"}) == 0);
  for (const char *part : {"A", "Common"}) {
    fs::copy(FIXTURES / part, root / "Content", fs::copy_options::recursive | fs::copy_options::overwrite_existing);
  }
  const fs::path descriptor = root / "Games" / "Projects" / "Isla.json";
  nlohmann::ordered_json json = nlohmann::ordered_json::parse(RootFixture::Read(descriptor), nullptr, false);
  EXPECT_TRUE(json.is_object());
  json["characterCatalog"] = {{"catalogId", "fixture-a"}, {"catalogVersion", "1.0.0"}, {"manifest", "Characters/FixtureA/1.0.0/catalog.json"}};
  RootFixture::Write(descriptor, json.dump(2) + "\n");
  const fs::path drawing = AeCharacterLab::DrawingsFolder(root, "Isla") / "Cabeza.json";

  std::shared_ptr<AeCharacterLab::Workbench> bench;
  SessionOptions options;
  options.home = workspace.Root() / "editor-home";
  options.captures = workspace.Root() / "capturas";
  fs::create_directories(options.captures);
  options.panels = [&bench](AeEditor::EditorApp &app) {
    AeEditor::AddBuiltinPanels(app);
    bench = AeCharacterLab::AddPanels(app); // como el runner del editor
  };
  Session session(options);
  EXPECT_TRUE(session.Start());
  AeEditor::EditorApp &app = session.App();
  app.OpenRoot(root);
  session.Frames(6);
  EXPECT_TRUE(app.View().IsOpen() && bench != nullptr);
  if (!app.View().IsOpen() || bench == nullptr) {
    return TestSupport::Result();
  }

  // 1. Ventana > Espacio de trabajo > Personajes abre sus tres paneles y la Consola, sin los del juego de la raíz.
  EXPECT_TRUE(ToWorkspace(session, "characters") && app.CurrentWorkspace() == Workspace::Characters);
  EXPECT_TRUE(app.IsPanelOpen(AeCharacterLab::CHARACTERS_PANEL) && app.IsPanelOpen(AeCharacterLab::CANVAS_PANEL) &&
              app.IsPanelOpen(AeCharacterLab::LAYERS_PANEL) && app.IsPanelOpen("console"));
  EXPECT_FALSE(app.IsPanelOpen("explorer") || app.IsPanelOpen("content") || app.IsPanelOpen("details") || app.IsPanelOpen("build"));

  // 2. El proyecto, con su catálogo abierto por el Character System.
  EXPECT_TRUE(session.Click("characterlab.project") && session.Click("characterlab.project.Isla"));
  session.Frames(2);
  EXPECT_TRUE(bench->Selected() != nullptr && bench->Catalog().catalog != nullptr && app.Probe().Find("characterlab.catalog").has_value());
  EXPECT_FALSE(app.Console().Filtered({AeEditor::LogLevel::Info, "CharacterLab opened the catalog fixture-a@1.0.0 of Isla"}).empty());

  // 3. Nuevo dibujo desde el panel: queda guardado en la raíz y abierto en el Lienzo.
  EXPECT_TRUE(session.Click("characterlab.new") && session.Click("characterlab.new.name"));
  session.Type(L"Cabeza");
  EXPECT_TRUE(session.Click("characterlab.new.create"));
  session.Frames(2);
  EXPECT_TRUE(bench->Document() != nullptr && bench->DrawingName() == "Cabeza" && fs::exists(drawing));
  if (bench->Document() == nullptr) {
    return TestSupport::Result();
  }
  const int width = bench->Document()->Width();
  EXPECT_TRUE(width == 32 && app.Probe().Find("characterlab.canvas.image").has_value());

  // 4. El Lienzo muestra la composición: dos píxeles pintados y el fondo a cuadros donde no hay nada.
  constexpr AeCharacterLab::Rgba RED{255, 0, 0, 255};
  constexpr AeCharacterLab::Rgba BLUE{0, 0, 255, 255};
  EXPECT_TRUE(bench->Document()->Paint(0, 0, RED) && bench->Document()->Paint(1, 0, BLUE));
  EXPECT_TRUE(Is(Shown(session, options.captures, "pintado-0", width, 0, 0), 255, 0, 0));
  EXPECT_TRUE(Is(Shown(session, options.captures, "pintado-1", width, 1, 0), 0, 0, 255));
  EXPECT_TRUE(Checker(Shown(session, options.captures, "pintado-2", width, 2, 0)));
  // Ocultar la capa desde el panel Capas se ve en el Lienzo; deshacer la vuelve a mostrar.
  EXPECT_TRUE(session.Click("characterlab.layer.0.visible") && !bench->Document()->Layers().Layers()[0].visible);
  EXPECT_TRUE(Checker(Shown(session, options.captures, "oculta", width, 0, 0)));
  EXPECT_TRUE(session.Click("characterlab.undo") && bench->Document()->Layers().Layers()[0].visible);
  EXPECT_TRUE(Is(Shown(session, options.captures, "visible", width, 0, 0), 255, 0, 0));

  // 5. Capas desde el panel: nueva, deshacer, rehacer, bloquear, elegir y subir.
  EXPECT_TRUE(session.Click("characterlab.layers.add") && bench->Document()->Layers().Count() == 2);
  EXPECT_TRUE(session.Click("characterlab.undo") && bench->Document()->Layers().Count() == 1);
  EXPECT_TRUE(session.Click("characterlab.redo") && bench->Document()->Layers().Count() == 2);
  EXPECT_TRUE(session.Click("characterlab.layer.1.locked") && bench->Document()->Layers().Layers()[1].locked);
  EXPECT_TRUE(session.Click("characterlab.layer.0") && bench->Document()->Active() == bench->Document()->Layers().Layers()[0].id);
  const AeCharacterLab::LayerId background = bench->Document()->Active();
  EXPECT_TRUE(session.Click("characterlab.layers.up") && bench->Document()->Layers().IndexOf(background) == 1u);
  EXPECT_TRUE(bench->Document()->UndoLabel() == AeCharacterLab::Strings::STEP_MOVE_LAYER);

  // 6. Cerrar guarda; un clic en la lista lo vuelve a abrir tal cual.
  EXPECT_TRUE(session.Click("characterlab.close") && bench->Document() == nullptr);
  std::string problem;
  std::optional<AeCharacterLab::DrawingDocument> saved = AeCharacterLab::LoadDrawing(drawing, problem);
  EXPECT_TRUE(saved && saved->Layers().Count() == 2 && saved->Layers().IndexOf(background) == 1u && saved->Composite().At(1, 0) == BLUE);
  EXPECT_TRUE(session.Click("characterlab.drawing.Cabeza") && bench->Document() != nullptr && bench->Document()->Layers().Count() == 2);

  // 7. Diez idas y vueltas entre General y Personajes: los paneles se cierran y se abren y el dibujo sigue abierto.
  for (int cycle = 0; cycle < 10; ++cycle) {
    EXPECT_TRUE(ToWorkspace(session, "general") && app.IsPanelOpen("explorer") && !app.IsPanelOpen(AeCharacterLab::CANVAS_PANEL));
    EXPECT_TRUE(ToWorkspace(session, "characters") && app.IsPanelOpen(AeCharacterLab::CANVAS_PANEL) && !app.IsPanelOpen("explorer"));
    EXPECT_TRUE(bench->Document() != nullptr && bench->DrawingName() == "Cabeza");
  }
  EXPECT_TRUE(Is(Shown(session, options.captures, "tras-ciclos", width, 1, 0), 0, 0, 255));

  // 8. Cerrar la raíz guarda y cierra el dibujo; los paneles dicen que falta una raíz.
  bench->Document()->Paint(2, 0, RED);
  app.CloseRoot();
  session.Frames(4);
  EXPECT_TRUE(bench->Document() == nullptr && bench->Projects().empty());
  saved = AeCharacterLab::LoadDrawing(drawing, problem);
  EXPECT_TRUE(saved && saved->Composite().At(2, 0) == RED);
  EXPECT_TRUE(session.Close());
  return TestSupport::Result();
}
