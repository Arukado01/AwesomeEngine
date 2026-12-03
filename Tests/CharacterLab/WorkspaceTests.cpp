// Espacio «Personajes» con una raíz real.
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/ImportFile.h"
#include "CharacterLab/Palette.h"
#include "CharacterLab/Raster.h"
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

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES; // fixtures A, B y Common con forma de Content/

  // Cambia de espacio de trabajo con clics.
  bool ToWorkspace(Session &session, const std::string &id) {
    return session.Click("menu.window") && session.Click("menu.window.workspace") && session.Click("menu.window.workspace." + id);
  }

  // Compara solo el color, sin el alfa.
  bool Is(const sf::Color &color, std::uint8_t r, std::uint8_t g, std::uint8_t b) { return color.r == r && color.g == g && color.b == b; }

  bool Checker(const sf::Color &color) { return Is(color, 204, 204, 204) || Is(color, 153, 153, 153); }

  // Color de un píxel del dibujo en una captura.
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
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // un fallo interno termina sin diálogo
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

  // Raíz con un juego que declara fixture-a@1.0.0.
  const TestSupport::TempWorkspace workspace("ae_characterlab_workspace");
  const fs::path root = workspace.Root() / "Taller";
  EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", "Isla", "--profile", "minimal@1", "--enable", "character-2d"}) == 0);
  for (const char *part : {"A", "Common"}) {
    fs::copy(FIXTURES / part, root / "Content", fs::copy_options::recursive | fs::copy_options::overwrite_existing);
  }
  // Rig y clip mínimos para una pieza de una celda.
  const fs::path fixtureA = root / "Content" / "Characters" / "FixtureA" / "1.0.0";
  RootFixture::Write(fixtureA / "rigs" / "tile.v1.json",
                     R"({"rigId": "tile.v1", "revision": 1, "projection": "topdown", "scale": 1, "canvas": [16, 16], "root": [8, 15], "directions": 4,
  "hysteresis": 0, "sockets": [{"socketId": "base"}], "layers": ["tile"], "order": {"S": ["tile"]}, "actions": {"still": "still"},
  "poses": {"still": {"S": [{"base": [8, 15]}]}},
  "fallbacks": [{"view": "N", "from": "S", "operation": "use"}, {"view": "E", "from": "S", "operation": "use"}, {"view": "W", "from": "S", "operation": "use"}]}
)");
  RootFixture::Write(fixtureA / "clips" / "still.json",
                     R"({"clipId": "still", "frames": 1, "fps": 1, "mode": "loop", "mirror": false, "entryMarks": [], "marks": []}
)");
  nlohmann::ordered_json manifest = nlohmann::ordered_json::parse(RootFixture::Read(fixtureA / "catalog.json"), nullptr, false);
  EXPECT_TRUE(manifest.is_object());
  manifest["rigs2d"].push_back("rigs/tile.v1.json");
  manifest["clips2d"].push_back("clips/still.json");
  RootFixture::Write(fixtureA / "catalog.json", manifest.dump(2) + "\n");
  const fs::path descriptor = root / "Games" / "Projects" / "Isla.json";
  nlohmann::ordered_json json = nlohmann::ordered_json::parse(RootFixture::Read(descriptor), nullptr, false);
  EXPECT_TRUE(json.is_object());
  json["characterCatalog"] = {{"catalogId", "fixture-a"}, {"catalogVersion", "1.0.0"}, {"manifest", "Characters/FixtureA/1.0.0/catalog.json"}};
  RootFixture::Write(descriptor, json.dump(2) + "\n");
  const fs::path drawing = AeCharacterLab::DrawingsFolder(root, "Isla") / "Cabeza.json";

  // Imagen del selector de prueba, nunca el del sistema.
  const fs::path patch = workspace.Root() / "fuera" / "Parche.png";
  AeCharacterLab::Bitmap patchPixels(4, 4); // verde abajo a la derecha para no tapar
  for (const AeCharacterLab::Point point : AeCharacterLab::RectanglePoints({2, 2}, {3, 3}, true)) {
    patchPixels.Set(point.x, point.y, AeCharacterLab::Rgba{0, 200, 0, 255});
  }
  EXPECT_TRUE(AeCharacterLab::WritePng(patch, patchPixels).empty());
  // Hoja con un bloque naranja de 8 x 10.
  const fs::path tile = workspace.Root() / "fuera" / "Ficha.png";
  constexpr AeCharacterLab::Rgba ORANGE{200, 120, 0, 255};
  AeCharacterLab::Bitmap tilePixels(16, 16);
  for (const AeCharacterLab::Point point : AeCharacterLab::RectanglePoints({4, 6}, {11, 15}, true)) {
    tilePixels.Set(point.x, point.y, ORANGE);
  }
  EXPECT_TRUE(AeCharacterLab::WritePng(tile, tilePixels).empty());
  fs::path picked = patch; // respuesta actual del selector de prueba

  std::shared_ptr<AeCharacterLab::Workbench> bench;
  SessionOptions options;
  options.pickFile = [&picked](const std::string &) -> std::optional<fs::path> { return picked; };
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

  // Ventana > Personajes abre sus paneles y la Consola.
  EXPECT_TRUE(ToWorkspace(session, "characters") && app.CurrentWorkspace() == Workspace::Characters);
  EXPECT_TRUE(app.IsPanelOpen(AeCharacterLab::CHARACTERS_PANEL) && app.IsPanelOpen(AeCharacterLab::CANVAS_PANEL) &&
              app.IsPanelOpen(AeCharacterLab::LAYERS_PANEL) && app.IsPanelOpen(AeCharacterLab::COLORS_PANEL) &&
              app.IsPanelOpen(AeCharacterLab::IMPORT_PANEL) && app.IsPanelOpen(AeCharacterLab::PREVIEW_PANEL) && app.IsPanelOpen("console"));
  EXPECT_FALSE(app.IsPanelOpen("explorer") || app.IsPanelOpen("content") || app.IsPanelOpen("details") || app.IsPanelOpen("build"));

  // El proyecto abre su catálogo.
  EXPECT_TRUE(session.Click("characterlab.project") && session.Click("characterlab.project.Isla"));
  session.Frames(2);
  EXPECT_TRUE(bench->Selected() != nullptr && bench->Catalog().catalog != nullptr && app.Probe().Find("characterlab.catalog").has_value());
  EXPECT_FALSE(app.Console().Filtered({AeEditor::LogLevel::Info, "CharacterLab opened the catalog fixture-a@1.0.0 of Isla"}).empty());

  // Un dibujo nuevo queda guardado y abierto.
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

  // El Lienzo muestra la composición sobre cuadros.
  constexpr AeCharacterLab::Rgba RED{255, 0, 0, 255};
  constexpr AeCharacterLab::Rgba BLUE{0, 0, 255, 255};
  EXPECT_TRUE(bench->Document()->Paint(0, 0, RED) && bench->Document()->Paint(1, 0, BLUE));
  EXPECT_TRUE(Is(Shown(session, options.captures, "pintado-0", width, 0, 0), 255, 0, 0));
  EXPECT_TRUE(Is(Shown(session, options.captures, "pintado-1", width, 1, 0), 0, 0, 255));
  EXPECT_TRUE(Checker(Shown(session, options.captures, "pintado-2", width, 2, 0)));
  // Ocultar una capa se ve en el Lienzo.
  EXPECT_TRUE(session.Click("characterlab.layer.0.visible") && !bench->Document()->Layers().Layers()[0].visible);
  EXPECT_TRUE(Checker(Shown(session, options.captures, "oculta", width, 0, 0)));
  EXPECT_TRUE(session.Click("characterlab.undo") && bench->Document()->Layers().Layers()[0].visible);
  EXPECT_TRUE(Is(Shown(session, options.captures, "visible", width, 0, 0), 255, 0, 0));

  // Operaciones de capas desde el panel.
  EXPECT_TRUE(session.Click("characterlab.layers.add") && bench->Document()->Layers().Count() == 2);
  EXPECT_TRUE(session.Click("characterlab.undo") && bench->Document()->Layers().Count() == 1);
  EXPECT_TRUE(session.Click("characterlab.redo") && bench->Document()->Layers().Count() == 2);
  EXPECT_TRUE(session.Click("characterlab.layer.1.locked") && bench->Document()->Layers().Layers()[1].locked);
  EXPECT_TRUE(session.Click("characterlab.layer.0") && bench->Document()->Active() == bench->Document()->Layers().Layers()[0].id);
  const AeCharacterLab::LayerId background = bench->Document()->Active();
  EXPECT_TRUE(session.Click("characterlab.layers.up") && bench->Document()->Layers().IndexOf(background) == 1u);
  EXPECT_TRUE(bench->Document()->UndoLabel() == AeCharacterLab::Strings::STEP_MOVE_LAYER);

  // Cerrar guarda y un clic lo reabre.
  EXPECT_TRUE(session.Click("characterlab.close") && bench->Document() == nullptr);
  std::string problem;
  std::optional<AeCharacterLab::DrawingDocument> saved = AeCharacterLab::LoadDrawing(drawing, problem);
  EXPECT_TRUE(saved && saved->Layers().Count() == 2 && saved->Layers().IndexOf(background) == 1u && saved->Composite().At(1, 0) == BLUE);
  EXPECT_TRUE(session.Click("characterlab.drawing.Cabeza") && bench->Document() != nullptr && bench->Document()->Layers().Count() == 2);

  // Dibuja con el ratón en el centro de cada píxel.
  const auto pixelAt = [&](int x, int y) {
    const std::optional<AeEditor::UiRect> image = app.Probe().Find("characterlab.canvas.image");
    const float zoom = image ? (image->max.x - image->min.x) / static_cast<float>(width) : 1.f;
    return image ? ImVec2(image->min.x + (static_cast<float>(x) + 0.5f) * zoom, image->min.y + (static_cast<float>(y) + 0.5f) * zoom) : ImVec2();
  };
  const auto stroke = [&](AeCharacterLab::Point from, AeCharacterLab::Point to) {
    session.Press(pixelAt(from.x, from.y));
    session.Move(pixelAt(to.x, to.y), 3);
    session.Release(pixelAt(to.x, to.y));
    session.Frames(2);
  };
  const auto activePixel = [&](int x, int y) { return bench->Document()->ActiveLayer()->pixels->At(x, y); };
  constexpr AeCharacterLab::Rgba BLACK{0, 0, 0, 255};
  constexpr AeCharacterLab::Rgba PALETTE_RED{0xd9, 0x36, 0x36, 255}; // la séptima muestra de la paleta básica
  EXPECT_TRUE(session.Click("characterlab.tool.pencil"));
  stroke({10, 10}, {14, 10});
  EXPECT_TRUE(activePixel(10, 10) == BLACK && activePixel(12, 10) == BLACK && activePixel(14, 10) == BLACK);
  EXPECT_TRUE(bench->Document()->UndoLabel() == AeCharacterLab::Strings::STEP_PAINT);
  // Una muestra de la paleta pasa a color principal.
  session.Run([&] { app.ShowPanel(AeCharacterLab::COLORS_PANEL); }, 4);
  EXPECT_TRUE(session.Click("characterlab.swatch.6") && session.Click("characterlab.tool.line"));
  stroke({2, 20}, {8, 20});
  EXPECT_TRUE(activePixel(2, 20) == PALETTE_RED && activePixel(5, 20) == PALETTE_RED && bench->Document()->UndoLabel() == AeCharacterLab::Strings::STEP_LINE);
  // Mover la línea seleccionada es un solo paso.
  EXPECT_TRUE(session.Click("characterlab.tool.select"));
  stroke({1, 19}, {9, 21});
  EXPECT_TRUE(session.Click("characterlab.tool.move"));
  stroke({5, 20}, {5, 25});
  EXPECT_TRUE(session.Click("characterlab.commit"));
  EXPECT_TRUE(activePixel(5, 25) == PALETTE_RED && activePixel(5, 20).a == 0 && bench->Document()->UndoLabel() == AeCharacterLab::Strings::STEP_MOVE_SELECTION);
  // El zoom entero crece con «+» y vuelve con «Ajustar».
  const std::optional<AeEditor::UiRect> fitted = app.Probe().Find("characterlab.canvas.image");
  EXPECT_TRUE(session.Click("characterlab.zoom.in"));
  const std::optional<AeEditor::UiRect> zoomed = app.Probe().Find("characterlab.canvas.image");
  EXPECT_TRUE(fitted && zoomed && zoomed->max.x - zoomed->min.x > fitted->max.x - fitted->min.x);
  EXPECT_TRUE(session.Click("characterlab.zoom.fit"));
  // Activar el espejo y fijar el eje son dos pasos.
  const std::size_t mirrorSteps = bench->Document()->UndoSteps();
  EXPECT_TRUE(session.Click("characterlab.mirror.horizontal") && bench->Document()->Mirror().horizontal && bench->Document()->UndoSteps() == mirrorSteps + 1);
  const std::optional<AeEditor::UiRect> axisField = app.Probe().Find("characterlab.mirror.axis_x");
  EXPECT_TRUE(axisField.has_value());
  if (axisField) {
    session.Click(ImVec2(axisField->min.x + 8.f, axisField->Center().y)); // el texto queda a la izquierda de + y -
    session.Type(L"10");
    session.PressEnter();
  }
  EXPECT_TRUE(bench->Document()->Mirror().axisX2 == 20 && bench->Document()->UndoSteps() == mirrorSteps + 2 && !bench->Document()->InTransaction());
  EXPECT_TRUE(bench->Document()->UndoLabel() == AeCharacterLab::Strings::STEP_SYMMETRY);
  EXPECT_TRUE(session.Click("characterlab.undo") && bench->Document()->Mirror().horizontal && bench->Document()->Mirror().axisX2 == width);
  EXPECT_TRUE(session.Click("characterlab.undo") && !bench->Document()->Mirror().horizontal);
  // Importa un PNG como capa y exporta el dibujo.
  EXPECT_TRUE(session.Click("characterlab.layers.import") && bench->Document()->Layers().Count() == 3 && bench->Document()->ActiveLayer()->name == "Parche");
  session.Run([&] { app.ShowPanel(AeCharacterLab::CHARACTERS_PANEL); }, 4);
  EXPECT_TRUE(session.Click("characterlab.export.drawing") && fs::exists(AeCharacterLab::ExportsFolder(root, "Isla") / "Cabeza.png"));

  // Mesa de importación con clics hasta la Vista previa.
  session.Run([&] { app.ShowPanel(AeCharacterLab::IMPORT_PANEL); }, 4);
  picked = tile;
  EXPECT_TRUE(session.Click("characterlab.sheet.import") && bench->Sheet() != nullptr && bench->SheetName() == "Ficha");
  if (bench->Sheet() != nullptr) {
    EXPECT_TRUE(session.Click("characterlab.tab.part"));
    EXPECT_TRUE(session.Click("characterlab.part.rig") && session.Click("characterlab.part.rig.tile.v1") && bench->Sheet()->Part().rig == "tile.v1");
    EXPECT_TRUE(session.Click("characterlab.fragment.0.layer") && session.Click("characterlab.fragment.0.layer.tile"));
    EXPECT_TRUE(session.Click("characterlab.fragment.0.socket") && session.Click("characterlab.fragment.0.socket.base"));
    EXPECT_TRUE(bench->Sheet()->Part().fragments.size() == 1 && bench->Sheet()->Part().fragments[0].layer == "tile" &&
                bench->Sheet()->Part().fragments[0].socket == "base");
    // Elige la celda y valida sin numerar a mano.
    const std::optional<AeEditor::UiRect> sheetImage = app.Probe().Find("characterlab.sheet.image");
    EXPECT_TRUE(sheetImage.has_value());
    if (sheetImage) {
      session.Click(sheetImage->Center());
    }
    EXPECT_TRUE(session.Click("characterlab.tab.labels"));
    EXPECT_TRUE(session.Click("characterlab.label.action") && session.Click("characterlab.label.action.still"));
    EXPECT_TRUE(session.Click("characterlab.label.view") && session.Click("characterlab.label.view.S"));
    EXPECT_TRUE(bench->Sheet()->Cells()[0].label.frame == -1);
    // Avisa del pivote fuera de la celda sin bloquear.
    EXPECT_TRUE(bench->Sheet()->SetDefaultPivot(AeCharacterLab::Point{20, 15}));
    session.Frames(2);
    EXPECT_TRUE(app.Probe().Find("characterlab.pivot_astray").has_value());
    EXPECT_TRUE(bench->Sheet()->SetDefaultPivot(AeCharacterLab::Point{8, 15}));
    session.Frames(2);
    EXPECT_FALSE(app.Probe().Find("characterlab.pivot_astray").has_value());
    EXPECT_TRUE(session.Click("characterlab.validate") && bench->Checked() && bench->Check().catalog != nullptr && bench->Check().regions == 1);
    const AeCharacterLab::CellLabel &label = bench->Sheet()->Cells()[0].label;
    EXPECT_TRUE(label.action == "still" && label.view == CharacterView::S && label.frame == 0 && bench->CheckCurrent());
    // Validar trae la Vista previa con zoom entero.
    session.Frames(2);
    const std::optional<AeEditor::UiRect> shown = app.Probe().Find("characterlab.preview.grid");
    EXPECT_TRUE(shown.has_value() && shown->max.x - shown->min.x >= 16.f * 8.f);
    const auto previewPixel = [&](const std::string &name, int x, int y) {
      session.Capture(name);
      sf::Image shot;
      const std::optional<AeEditor::UiRect> grid = app.Probe().Find("characterlab.preview.grid");
      if (!grid || !shot.loadFromFile(options.captures / (name + ".png"))) {
        return sf::Color::Transparent;
      }
      const float zoom = (grid->max.x - grid->min.x) / 16.f;
      const ImVec2 origin = session.Origin();
      const float px = grid->min.x - origin.x + (static_cast<float>(x) + 0.5f) * zoom;
      const float py = grid->min.y - origin.y + (static_cast<float>(y) + 0.5f) * zoom;
      if (px < 0.f || py < 0.f || px >= static_cast<float>(shot.getSize().x) || py >= static_cast<float>(shot.getSize().y)) {
        return sf::Color::Transparent;
      }
      return shot.getPixel(sf::Vector2u(static_cast<unsigned>(px), static_cast<unsigned>(py)));
    };
    EXPECT_TRUE(Is(previewPixel("vista-previa-arte", 7, 9), ORANGE.r, ORANGE.g, ORANGE.b));
    EXPECT_TRUE(Is(previewPixel("vista-previa-fondo", 1, 1), 56, 56, 60));

    // Publicar con clics muestra antes la versión nueva.
    session.Run([&] { app.ShowPanel(AeCharacterLab::IMPORT_PANEL); }, 4);
    EXPECT_TRUE(session.Click("characterlab.publish") && app.Probe().Find("characterlab.publish.plan").has_value());
    EXPECT_FALSE(fs::exists(root / "Content" / "Characters" / "FixtureA" / "1.1.0"));
    EXPECT_TRUE(session.Click("characterlab.publish.confirm"));
    session.Frames(4);
    EXPECT_TRUE(fs::exists(root / "Content" / "Characters" / "FixtureA" / "1.1.0" / "parts" / "ficha.json") &&
                fs::exists(root / "Content" / "Textures" / "FixtureA" / "1.1.0" / "ficha.png"));
    EXPECT_TRUE(RootFixture::Read(descriptor).find("Characters/FixtureA/1.1.0/catalog.json") != std::string::npos);
    EXPECT_TRUE(bench->Catalog().catalog != nullptr && bench->Catalog().catalog->Identity() == "fixture-a@1.1.0" && !bench->Checked());
    EXPECT_TRUE(app.Probe().Find("characterlab.publish.result").has_value());
    EXPECT_FALSE(app.Console().Filtered({AeEditor::LogLevel::Info, "CharacterLab published the part 'ficha' in fixture-a@1.1.0"}).empty());
  }

  // El dibujo abierto pasa a la mesa como hoja.
  session.Run([&] { app.ShowPanel(AeCharacterLab::CHARACTERS_PANEL); }, 4);
  EXPECT_TRUE(session.Click("characterlab.part_from_canvas"));
  session.Frames(2);
  EXPECT_TRUE(bench->Sheet() != nullptr && bench->SheetName() == "Cabeza" && bench->Document() != nullptr && app.IsPanelOpen(AeCharacterLab::IMPORT_PANEL));
  if (bench->Sheet() != nullptr && bench->Document() != nullptr) {
    EXPECT_TRUE(bench->Sheet()->Image() == bench->Document()->Composite() && bench->Sheet()->Part().id == "cabeza");
  }
  EXPECT_TRUE(fs::exists(AeCharacterLab::ImportsFolder(root, "Isla") / "Cabeza.png") && fs::exists(AeCharacterLab::ImportsFolder(root, "Isla") / "Cabeza.json"));

  // Diez cambios de espacio de trabajo conservan el dibujo.
  for (int cycle = 0; cycle < 10; ++cycle) {
    EXPECT_TRUE(ToWorkspace(session, "general") && app.IsPanelOpen("explorer") && !app.IsPanelOpen(AeCharacterLab::CANVAS_PANEL));
    EXPECT_TRUE(ToWorkspace(session, "characters") && app.IsPanelOpen(AeCharacterLab::CANVAS_PANEL) && !app.IsPanelOpen("explorer"));
    EXPECT_TRUE(bench->Document() != nullptr && bench->DrawingName() == "Cabeza");
  }
  EXPECT_TRUE(Is(Shown(session, options.captures, "tras-ciclos", width, 1, 0), 0, 0, 255));

  // Cerrar la raíz guarda también lo que flota.
  EXPECT_TRUE(session.Click("characterlab.tool.select"));
  stroke({2, 2}, {3, 3});
  EXPECT_TRUE(session.Click("characterlab.tool.move"));
  stroke({2, 2}, {12, 2});
  bench->Document()->Paint(2, 0, RED);
  app.CloseRoot();
  session.Frames(4);
  EXPECT_TRUE(bench->Document() == nullptr && bench->Sheet() == nullptr && bench->Projects().empty());
  EXPECT_TRUE(fs::exists(AeCharacterLab::ImportsFolder(root, "Isla") / "Ficha.json") && fs::exists(AeCharacterLab::ImportsFolder(root, "Isla") / "Ficha.png"));
  saved = AeCharacterLab::LoadDrawing(drawing, problem);
  EXPECT_TRUE(saved && saved->Composite().At(2, 0) == RED);
  EXPECT_TRUE(saved && saved->Composite().At(12, 2) == (AeCharacterLab::Rgba{0, 200, 0, 255}) && saved->Composite().At(2, 2) != (AeCharacterLab::Rgba{0, 200, 0, 255}));
  EXPECT_TRUE(session.Close());
  return TestSupport::Result();
}
