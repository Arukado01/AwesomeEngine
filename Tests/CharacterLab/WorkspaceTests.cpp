// Espacio «Personajes» con una raíz real.
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/ImportFile.h"
#include "CharacterLab/Palette.h"
#include "CharacterLab/Raster.h"
#include "CharacterLab/RigParts.h"
#include "CharacterLab/Strings.h"
#include "CharacterLab/Workbench.h"
#include "CharacterLab/Workspace.h"
#include "Editor/EditorApp.h"
#include "Editor/Panels/LevelPanels.h"
#include "EditorSession.h"
#include "ProjectGenerator/Text.h"
#include "RootFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"
#include "Utils/Sha256.h"

#include <SFML/Graphics/Image.hpp>

#include <imgui_internal.h>
#include <nlohmann/json.hpp>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace {
  using namespace EditorTest;
  using AeEditor::Workspace;

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES; // fixtures A, B y Common con forma de Content/

  // Cambia de espacio de trabajo con clics.
  bool ToWorkspace(Session &session, const std::string &id) {
    return session.Click("menu.window") && session.Click("menu.window.workspace." + id);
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

  // Catálogo people@1.0.0 con torso y cabeza.
  void WritePeople(const fs::path &content) {
    const fs::path folder = content / "Characters" / "People" / "1.0.0";
    AeCharacterLab::Bitmap base(16, 16);
    for (const AeCharacterLab::Point point : AeCharacterLab::RectanglePoints({0, 0}, {7, 9}, true)) {
      base.Set(point.x, point.y, AeCharacterLab::Rgba{90, 90, 90, 255});
    }
    for (const AeCharacterLab::Point point : AeCharacterLab::RectanglePoints({8, 0}, {13, 5}, true)) {
      base.Set(point.x, point.y, AeCharacterLab::Rgba{200, 120, 0, 255});
    }
    const std::string page = AeCharacterLab::PngBytes(base).value_or("");
    RootFixture::Write(content / "Textures" / "People" / "1.0.0" / "base.png", page);
    RootFixture::Write(folder / "rigs" / "person.v1.json",
                       R"({"rigId": "person.v1", "revision": 1, "projection": "topdown", "scale": 1, "canvas": [16, 24], "root": [8, 23], "directions": 4,
  "hysteresis": 0, "sockets": [{"socketId": "hips"}, {"socketId": "neck"}], "layers": ["torso", "head"], "order": {"S": ["torso", "head"]},
  "actions": {"still": "still", "wave": "wave"},
  "poses": {"still": {"S": [{"hips": [8, 23], "neck": [8, 12]}]}, "wave": {"S": [{"hips": [8, 23], "neck": [8, 12]}, {"hips": [8, 23], "neck": [8, 12]}]}},
  "fallbacks": [{"view": "N", "from": "S", "operation": "use"}, {"view": "E", "from": "S", "operation": "use"}, {"view": "W", "from": "S", "operation": "use"}]}
)");
    // «wave» comprueba que el reloj de la Vista previa avanza.
    RootFixture::Write(folder / "clips" / "still.json", R"({"clipId": "still", "frames": 1, "fps": 1, "mode": "loop", "mirror": false, "entryMarks": [], "marks": []}
)");
    RootFixture::Write(folder / "clips" / "wave.json", R"({"clipId": "wave", "frames": 2, "fps": 1, "mode": "loop", "mirror": false, "entryMarks": [], "marks": []}
)");
    RootFixture::Write(folder / "parts" / "body0.json", R"({"partId": "body0", "slot": "torso", "families": ["people"], "variants": ["standard"], "channels": [],
  "visibilityEditable": false, "representations": {"2d": {"mirror": false, "hides": [],
  "regions": {"body0.s": {"page": "base", "rect": [0, 0, 8, 10], "pivot": [4, 9]}},
  "fragments": [{"fragmentId": "body", "layer": "torso", "socket": "hips", "poses": {"still": {"S": ["body0.s"]}, "wave": {"S": ["body0.s", "body0.s"]}}}]}}}
)");
    RootFixture::Write(folder / "parts" / "head0.json", R"({"partId": "head0", "slot": "head", "families": ["people"], "variants": ["standard"], "channels": [],
  "visibilityEditable": false, "representations": {"2d": {"mirror": false, "hides": [],
  "regions": {"head0.s": {"page": "base", "rect": [8, 0, 6, 6], "pivot": [3, 5]}},
  "fragments": [{"fragmentId": "head", "layer": "head", "socket": "neck", "poses": {"still": {"S": ["head0.s"]}, "wave": {"S": ["head0.s", "head0.s"]}}}]}}}
)");
    RootFixture::Write(folder / "definitions" / "person.json", R"({"definitionId": "person", "familyId": "people", "slots": [
  {"slot": "torso", "required": true, "fallback": "body0", "accepts": ["body0"]},
  {"slot": "head", "required": true, "fallback": "head0", "accepts": ["head0"]}], "representations": {"2d": "person.v1"}}
)");
    nlohmann::ordered_json manifest{{"schemaVersion", 1},
                                    {"catalogId", "people"},
                                    {"catalogVersion", "1.0.0"},
                                    {"shared", false},
                                    {"imports", nlohmann::ordered_json::array()},
                                    {"definitions", {"definitions/person.json"}},
                                    {"parts", {"parts/body0.json", "parts/head0.json"}},
                                    {"rigs2d", {"rigs/person.v1.json"}},
                                    {"clips2d", {"clips/still.json", "clips/wave.json"}},
                                    {"pages", nlohmann::ordered_json::array({nlohmann::ordered_json{
                                                  {"pageId", "base"}, {"texture", "People/1.0.0/base.png"}, {"width", 16}, {"height", 16}, {"sha256", Sha256Hex(page)}}})},
                                    {"migrations", nlohmann::ordered_json::array()}};
    RootFixture::Write(folder / "catalog.json", manifest.dump(2) + "\n");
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
  // Otro juego con people@1.0.0 para la vista ensamblada.
  EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", "Gente", "--profile", "minimal@1", "--enable", "character-2d"}) == 0);
  WritePeople(root / "Content");
  const fs::path gente = root / "Games" / "Projects" / "Gente.json";
  nlohmann::ordered_json people = nlohmann::ordered_json::parse(RootFixture::Read(gente), nullptr, false);
  EXPECT_TRUE(people.is_object());
  people["characterCatalog"] = {{"catalogId", "people"}, {"catalogVersion", "1.0.0"}, {"manifest", "Characters/People/1.0.0/catalog.json"}};
  RootFixture::Write(gente, people.dump(2) + "\n");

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
  // Cabeza blanca tintable en dos celdas.
  const fs::path whiteHead = workspace.Root() / "fuera" / "Blanca.png";
  AeCharacterLab::Bitmap whitePixels(32, 16);
  for (const AeCharacterLab::Point point : AeCharacterLab::RectanglePoints({5, 10}, {10, 15}, true)) {
    whitePixels.Set(point.x, point.y, AeCharacterLab::Rgba{255, 255, 255, 255});
  }
  for (const AeCharacterLab::Point point : AeCharacterLab::RectanglePoints({21, 6}, {26, 11}, true)) {
    whitePixels.Set(point.x, point.y, AeCharacterLab::Rgba{255, 255, 255, 255});
  }
  EXPECT_TRUE(AeCharacterLab::WritePng(whiteHead, whitePixels).empty());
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
    (void)AeEditor::AddLevelPanels(app); // también los de Niveles, con dos «Capas»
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

  // El menú Ventana no repite IDs.
  const auto clean = [&](const std::string &probe) {
    const std::optional<AeEditor::UiRect> rect = app.Probe().Find(probe);
    if (!rect) {
      std::fprintf(stderr, "no está en el menú Ventana: %s\n", probe.c_str());
      return false;
    }
    session.Move(rect->Center(), 3);
    if (GImGui->DebugDrawIdConflicts != 0) {
      const ImGuiWindow *window = GImGui->HoveredWindow;
      std::fprintf(stderr, "ID repetido 0x%08X con el ratón en %s (ventana %s)\n", GImGui->DebugDrawIdConflicts, probe.c_str(), window ? window->Name : "ninguna");
    }
    return GImGui->DebugDrawIdConflicts == 0;
  };
  EXPECT_TRUE(session.Click("menu.window"));
  // El panel Niveles va dentro de su grupo.
  EXPECT_FALSE(app.Probe().Find("menu.window.panel.levels").has_value() || app.Probe().Find("menu.window.panel.layers").has_value());
  for (const char *probe : {"menu.window.workspace.general", "menu.window.workspace.debug", "menu.window.workspace.characters", "menu.window.workspace.levels",
                            "menu.window.panel.console", "menu.window.group.game", "menu.window.group.characters", "menu.window.group.levels",
                            "menu.window.group.other", "menu.window.save", "menu.window.load", "menu.window.reset"}) {
    EXPECT_TRUE(clean(probe));
  }
  EXPECT_FALSE(app.Probe().Find("menu.window.group.debug").has_value()); // sin juego no sale el grupo Depuración
  EXPECT_TRUE(session.Click("menu.window.group.characters") && clean("menu.window.panel." + std::string(AeCharacterLab::LAYERS_PANEL)));
  EXPECT_FALSE(app.Probe().Find("menu.window.panel.layers").has_value()); // las Capas de Niveles no están entre las de Personajes
  EXPECT_TRUE(session.Click("menu.window.group.levels") && clean("menu.window.panel.layers") && clean("menu.window.panel.levels"));
  // Abre un panel de otro grupo sin cambiar de espacio.
  EXPECT_TRUE(session.Click("menu.window.panel.prefabs") && app.IsPanelOpen("prefabs") && app.CurrentWorkspace() == Workspace::General);
  session.Run([&] { app.SetPanelOpen("prefabs", false); }, 2);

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
  // Lleva los controles de la mesa arriba o abajo.
  const auto scrollControls = [&](bool bottom) {
    session.Run(
        [bottom] {
          for (ImGuiWindow *window : GImGui->Windows) {
            if (std::string_view(window->Name).find("##import-controls") != std::string_view::npos) {
              ImGui::SetScrollY(window, bottom ? 100000.f : 0.f);
            }
          }
        },
        4);
  };
  session.Run([&] { app.ShowPanel(AeCharacterLab::IMPORT_PANEL); }, 4);
  picked = tile;
  EXPECT_TRUE(session.Click("characterlab.sheet.import") && bench->Sheet() != nullptr && bench->SheetName() == "Ficha");
  if (bench->Sheet() != nullptr) {
    EXPECT_TRUE(session.Click("characterlab.tab.part"));
    EXPECT_TRUE(session.Click("characterlab.part.rig") && session.Click("characterlab.part.rig.tile.v1") && bench->Sheet()->Part().rig == "tile.v1");
    scrollControls(true);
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
    scrollControls(false);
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

  // Cada capa visible da una celda y un fragmento.
  std::size_t painted = 0;
  if (bench->Document() != nullptr) {
    for (const AeCharacterLab::Layer &layer : bench->Document()->Layers().Layers()) {
      painted += layer.visible && layer.opacity > 0 && layer.pixels && !layer.pixels->Empty() ? 1 : 0;
    }
  }
  session.Run([&] { app.ShowPanel(AeCharacterLab::CHARACTERS_PANEL); }, 4);
  EXPECT_TRUE(session.Click("characterlab.part_from_layers"));
  session.Frames(2);
  EXPECT_TRUE(bench->Sheet() != nullptr && bench->SheetName() == "Cabeza-2" && app.IsPanelOpen(AeCharacterLab::IMPORT_PANEL));
  if (bench->Sheet() != nullptr) {
    EXPECT_TRUE(painted >= 2 && bench->Sheet()->Cells().size() == painted && bench->Sheet()->Part().fragments.size() == painted);
  }
  EXPECT_FALSE(app.Console().Filtered({AeEditor::LogLevel::Info, "CharacterLab split the drawing Cabeza into"}).empty());
  // Cada fragmento tiene su propio canal.
  if (bench->Sheet() != nullptr && bench->Sheet()->Part().fragments.size() >= 2) {
    AeCharacterLab::PartSpec layered = bench->Sheet()->Part();
    layered.channels = {"tinte"};
    EXPECT_TRUE(bench->Sheet()->SetPart(layered));
    session.Frames(2);
    const auto channels = [&] {
      std::string all;
      for (std::size_t i = 0; i < bench->Sheet()->Part().fragments.size(); ++i) {
        all += (i == 0 ? "" : ",") + bench->Sheet()->Part().fragments[i].channel;
      }
      return all;
    };
    EXPECT_TRUE(session.Click("characterlab.tab.part"));
    scrollControls(true); // con tres hojas los fragmentos quedan fuera de vista
    EXPECT_TRUE(session.Click("characterlab.fragment.1.channel") && session.Click("characterlab.fragment.1.channel.tinte"));
    session.Frames(2);
    const std::string afterSecond = channels();
    EXPECT_TRUE(afterSecond.starts_with(",tinte"));
    EXPECT_TRUE(session.Click("characterlab.fragment.0.channel") && session.Click("characterlab.fragment.0.channel.tinte"));
    session.Frames(2);
    EXPECT_TRUE(session.Click("characterlab.fragment.0.channel") && session.Click("characterlab.fragment.0.channel.none"));
    session.Frames(2);
    const std::string afterNone = channels();
    EXPECT_TRUE(afterNone.starts_with(",tinte"));
    std::fprintf(stderr, "canales tras elegir el segundo: [%s]; tras quitar el primero: [%s]\n", afterSecond.c_str(), afterNone.c_str());
    scrollControls(false);
    EXPECT_TRUE(session.Click("characterlab.tab.labels"));
  }

  // La cabeza tintable se ve sobre el torso gris.
  session.Run([&] { app.ShowPanel(AeCharacterLab::CHARACTERS_PANEL); }, 4);
  EXPECT_TRUE(session.Click("characterlab.project") && session.Click("characterlab.project.Gente"));
  session.Frames(2);
  EXPECT_TRUE(bench->Catalog().catalog != nullptr && bench->Catalog().catalog->Identity() == "people@1.0.0");
  session.Run([&] { app.ShowPanel(AeCharacterLab::IMPORT_PANEL); }, 4);
  picked = whiteHead;
  EXPECT_TRUE(session.Click("characterlab.sheet.import") && bench->Sheet() != nullptr && bench->SheetName() == "Blanca");
  if (bench->Sheet() != nullptr) {
    AeCharacterLab::ImportSheet &white = *bench->Sheet();
    AeCharacterLab::PartSpec head = white.Part();
    head.id = "blanca";
    head.slot = "head";
    head.channels = {"piel"};
    head.fragments = {{"cara", "head", "neck", ""}};
    std::string cut;
    EXPECT_TRUE(head.rig == "person.v1" && head.family == "people" && white.SetPart(head));
    // Celdas para «still» y los dos cuadros de «wave».
    EXPECT_TRUE(white.CutGrid(AeCharacterLab::GridSpec{0, 0, 16, 16, 0, 0, 2, 1}, cut) && white.AddCell({0, 0, 16, 16}, cut));
    EXPECT_TRUE(white.SetAction({0}, "still") && white.SetAction({1, 2}, "wave") && white.SetView({0, 1, 2}, CharacterView::S) && white.Number({2}, 0) &&
                white.Number({1}, 1));
    // El desplegable de canal cabe en la pestaña Pieza.
    session.Frames(2);
    EXPECT_TRUE(session.Click("characterlab.tab.part"));
    scrollControls(true);
    EXPECT_TRUE(session.Click("characterlab.fragment.0.channel") && session.Click("characterlab.fragment.0.channel.piel"));
    EXPECT_TRUE(white.Part().fragments.size() == 1 && white.Part().fragments[0].channel == "piel");
    // Con Etiquetas, Validar queda a la vista.
    scrollControls(false);
    EXPECT_TRUE(session.Click("characterlab.tab.labels"));
    session.Frames(2); // Validar baja al alargarse la lista
    EXPECT_TRUE(session.Click("characterlab.validate"));
    EXPECT_TRUE(bench->Checked() && bench->Check().catalog != nullptr);
    EXPECT_TRUE(bench->Check().assembled != nullptr);
    for (const std::string &line : bench->Check().problems) {
      std::fprintf(stderr, "check blanca: %s\n", line.c_str());
    }
    if (!bench->Check().assemblyProblem.empty()) {
      std::fprintf(stderr, "assembly blanca: %s\n", bench->Check().assemblyProblem.c_str());
    }
    session.Frames(2);
    EXPECT_TRUE(app.Probe().Find("characterlab.preview.together").has_value());
    EXPECT_TRUE(Is(previewPixel("ensamblada-torso", 7, 18), 90, 90, 90));
    EXPECT_TRUE(Is(previewPixel("ensamblada-cabeza", 7, 10), 255, 255, 255));
    EXPECT_TRUE(session.Click("characterlab.preview.channel.piel.primary"));
    session.Frames(2);
    EXPECT_TRUE(Is(previewPixel("ensamblada-tinte", 7, 10), PALETTE_RED.r, PALETTE_RED.g, PALETTE_RED.b));
    EXPECT_TRUE(Is(previewPixel("ensamblada-torso-igual", 7, 18), 90, 90, 90));
    // El reloj de cada actor sigue entre frames.
    EXPECT_TRUE(session.Click("characterlab.preview.play") && session.Click("characterlab.preview.restart"));
    session.Frames(2);
    EXPECT_TRUE(Is(previewPixel("paso-0-abajo", 7, 24 + 11), PALETTE_RED.r, PALETTE_RED.g, PALETTE_RED.b));
    EXPECT_TRUE(Is(previewPixel("paso-0-arriba", 7, 24 + 4), 56, 56, 60));
    EXPECT_TRUE(session.Click("characterlab.preview.step"));
    session.Frames(4);
    EXPECT_TRUE(Is(previewPixel("paso-1-arriba", 7, 24 + 4), PALETTE_RED.r, PALETTE_RED.g, PALETTE_RED.b));
    EXPECT_TRUE(Is(previewPixel("paso-1-abajo", 7, 24 + 11), 56, 56, 60));
    // Sin «Con las otras piezas», la cabeza sale sola.
    EXPECT_TRUE(session.Click("characterlab.preview.assemble"));
    session.Frames(2);
    EXPECT_TRUE(Is(previewPixel("sola-sin-torso", 7, 18), 56, 56, 60) && Is(previewPixel("sola-cabeza", 7, 10), PALETTE_RED.r, PALETTE_RED.g, PALETTE_RED.b));
    EXPECT_TRUE(session.Click("characterlab.preview.assemble"));
    // Publica la cabeza blanca para ensamblarla después.
    session.Run([&] { app.ShowPanel(AeCharacterLab::IMPORT_PANEL); }, 4);
    scrollControls(true);
    EXPECT_TRUE(session.Click("characterlab.publish") && session.Click("characterlab.publish.confirm"));
    session.Frames(4);
    EXPECT_TRUE(bench->Catalog().catalog != nullptr && bench->Catalog().catalog->Identity() == "people@1.1.0");
    scrollControls(false);
  }

  // Dos actores con su propia apariencia en Gente.

  // Color de un píxel en la rejilla del panel.
  const auto lookPixel = [&](const std::string &name, int actor, const std::string &view, int x, int y) {
    // Pone el ratón sobre la rejilla para evitar tooltips.
    if (const std::optional<AeEditor::UiRect> grid = app.Probe().Find("characterlab.appearance.grid")) {
      session.Move(ImVec2(grid->min.x + 1.f, grid->min.y + 1.f), 2);
    }
    session.Capture(name);
    sf::Image shot;
    const std::optional<AeEditor::UiRect> cell = app.Probe().Find("characterlab.appearance.cell." + std::to_string(actor) + "." + view);
    if (!cell || !shot.loadFromFile(options.captures / (name + ".png"))) {
      std::fprintf(stderr, "sin celda o sin captura: %s\n", name.c_str());
      return sf::Color::Transparent;
    }
    const float zoom = (cell->max.x - cell->min.x) / 16.f;
    const ImVec2 origin = session.Origin();
    const float px = cell->min.x - origin.x + (static_cast<float>(x) + 0.5f) * zoom;
    const float py = cell->min.y - origin.y + (static_cast<float>(y) + 0.5f) * zoom;
    if (px < 0.f || py < 0.f || px >= static_cast<float>(shot.getSize().x) || py >= static_cast<float>(shot.getSize().y)) {
      return sf::Color::Transparent;
    }
    return shot.getPixel(sf::Vector2u(static_cast<unsigned>(px), static_cast<unsigned>(py)));
  };
  // Lleva los controles del panel arriba o abajo.
  const auto scrollLook = [&](bool bottom) {
    session.Run(
        [bottom] {
          for (ImGuiWindow *window : GImGui->Windows) {
            if (std::string_view(window->Name).find("##appearance-controls") != std::string_view::npos) {
              ImGui::SetScrollY(window, bottom ? 100000.f : 0.f);
            }
          }
        },
        4);
  };
  constexpr sf::Color ORANGE_HEAD(200, 120, 0);
  const auto isColor = [](const sf::Color &color, const sf::Color &expected) { return Is(color, expected.r, expected.g, expected.b); };
  session.Run([&] { app.ShowPanel(AeCharacterLab::APPEARANCE_PANEL); }, 4);
  EXPECT_TRUE(app.IsPanelOpen(AeCharacterLab::APPEARANCE_PANEL) && app.Probe().Find("characterlab.appearance.grid").has_value());
  // Ambos parten con torso gris y cabeza naranja.
  EXPECT_TRUE(Is(lookPixel("personaje-inicio-torso", 0, "S", 7, 18), 90, 90, 90) && isColor(lookPixel("personaje-inicio-cabeza", 0, "S", 7, 10), ORANGE_HEAD));
  EXPECT_TRUE(isColor(lookPixel("personaje-inicio-otro", 1, "S", 7, 10), ORANGE_HEAD));
  // Aceptar la cabeza publica people@1.2.0.
  EXPECT_TRUE(session.Click("characterlab.appearance.tab.accept"));
  EXPECT_TRUE(session.Click("characterlab.appearance.accept.head.blanca"));
  scrollLook(true);
  EXPECT_TRUE(session.Click("characterlab.appearance.publish") && app.Probe().Find("characterlab.appearance.publish.plan").has_value());
  EXPECT_FALSE(fs::exists(root / "Content" / "Characters" / "People" / "1.2.0"));
  EXPECT_TRUE(session.Click("characterlab.appearance.publish.confirm"));
  session.Frames(4);
  EXPECT_TRUE(bench->Catalog().catalog != nullptr && bench->Catalog().catalog->Identity() == "people@1.2.0");
  EXPECT_TRUE(RootFixture::Read(gente).find("Characters/People/1.2.0/catalog.json") != std::string::npos);
  const nlohmann::json person = nlohmann::json::parse(RootFixture::Read(root / "Content" / "Characters" / "People" / "1.2.0" / "definitions" / "person.json"), nullptr, false);
  EXPECT_TRUE(person.is_object() && person["slots"][1]["accepts"] == (nlohmann::json{"head0", "blanca"}) && person["slots"][1]["fallback"] == "head0");
  EXPECT_TRUE(app.Probe().Find("characterlab.appearance.publish.result").has_value());
  EXPECT_FALSE(app.Console().Filtered({AeEditor::LogLevel::Info, "CharacterLab published the definition 'person' in people@1.2.0"}).empty());
  scrollLook(false);
  EXPECT_TRUE(app.Probe().Find("characterlab.appearance.note").has_value()); // los actores pasan a la versión nueva con lo suyo
  // Solo el segundo actor lleva la cabeza blanca teñida.
  EXPECT_TRUE(session.Click("characterlab.appearance.actor.1") && session.Click("characterlab.appearance.tab.look"));
  EXPECT_TRUE(session.Click("characterlab.appearance.slot.head.part") && session.Click("characterlab.appearance.slot.head.part.blanca"));
  EXPECT_TRUE(session.Click("characterlab.appearance.slot.head.channel.piel.primary"));
  EXPECT_TRUE(app.Probe().Find("characterlab.appearance.pending").has_value());
  EXPECT_TRUE(isColor(lookPixel("personaje-sin-aplicar", 1, "S", 7, 10), ORANGE_HEAD)); // aún no se aplicó
  EXPECT_TRUE(session.Click("characterlab.appearance.apply"));
  session.Frames(2);
  EXPECT_FALSE(app.Probe().Find("characterlab.appearance.pending").has_value());
  EXPECT_TRUE(Is(lookPixel("personaje-segundo", 1, "S", 7, 10), PALETTE_RED.r, PALETTE_RED.g, PALETTE_RED.b));
  EXPECT_TRUE(isColor(lookPixel("personaje-primero", 0, "S", 7, 10), ORANGE_HEAD) && Is(lookPixel("personaje-torso", 1, "S", 7, 18), 90, 90, 90));
  // Ocultar la cabeza naranja se rechaza sin cambios.
  EXPECT_TRUE(session.Click("characterlab.appearance.actor.0") && session.Click("characterlab.appearance.slot.head.visible"));
  EXPECT_TRUE(session.Click("characterlab.appearance.apply"));
  session.Frames(2);
  EXPECT_TRUE(app.Probe().Find("characterlab.appearance.problems").has_value());
  EXPECT_TRUE(isColor(lookPixel("personaje-rechazo", 0, "S", 7, 10), ORANGE_HEAD));
  EXPECT_TRUE(session.Click("characterlab.appearance.cancel"));
  session.Frames(2);
  EXPECT_TRUE(!app.Probe().Find("characterlab.appearance.problems").has_value() && !app.Probe().Find("characterlab.appearance.pending").has_value());
  // En pausa, «Paso» avanza solo el segundo actor.
  EXPECT_TRUE(session.Click("characterlab.appearance.action") && session.Click("characterlab.appearance.action.wave"));
  EXPECT_TRUE(session.Click("characterlab.appearance.play") && session.Click("characterlab.appearance.restart"));
  session.Frames(2);
  EXPECT_TRUE(Is(lookPixel("personaje-cuadro-0", 1, "S", 7, 11), PALETTE_RED.r, PALETTE_RED.g, PALETTE_RED.b));
  EXPECT_TRUE(session.Click("characterlab.appearance.step"));
  session.Frames(2);
  EXPECT_TRUE(Is(lookPixel("personaje-cuadro-1", 1, "S", 7, 4), PALETTE_RED.r, PALETTE_RED.g, PALETTE_RED.b) &&
              Is(lookPixel("personaje-cuadro-1-abajo", 1, "S", 7, 11), 56, 56, 60));
  EXPECT_TRUE(isColor(lookPixel("personaje-cuadro-1-otro", 0, "S", 7, 10), ORANGE_HEAD));
  // Equipar en pausa no toca el reloj.
  EXPECT_TRUE(session.Click("characterlab.appearance.actor.1"));
  EXPECT_TRUE(session.Click("characterlab.appearance.slot.head.part") && session.Click("characterlab.appearance.slot.head.part.head0") &&
              session.Click("characterlab.appearance.apply"));
  EXPECT_TRUE(session.Click("characterlab.appearance.slot.head.part") && session.Click("characterlab.appearance.slot.head.part.blanca") &&
              session.Click("characterlab.appearance.apply"));
  session.Frames(2);
  EXPECT_TRUE(Is(lookPixel("personaje-equipar-en-pausa", 1, "S", 7, 4), 255, 255, 255) && Is(lookPixel("personaje-equipar-abajo", 1, "S", 7, 11), 56, 56, 60));
  // Todas las vistas salen de S en este rig.
  EXPECT_TRUE(session.Click("characterlab.appearance.all_views"));
  session.Frames(2);
  EXPECT_TRUE(app.Probe().Find("characterlab.appearance.cell.1.N").has_value() && app.Probe().Find("characterlab.appearance.cell.0.W").has_value());
  EXPECT_TRUE(session.Click("characterlab.appearance.tab.coverage") && session.Click("characterlab.appearance.coverage"));
  session.Frames(2);
  EXPECT_TRUE(app.Probe().Find("characterlab.appearance.coverage.result").has_value());
  EXPECT_TRUE(session.Click("characterlab.appearance.all_views") && session.Click("characterlab.appearance.play"));

  // Guarda la apariencia del segundo actor en su slot.
  EXPECT_TRUE(session.Click("characterlab.appearance.action") && session.Click("characterlab.appearance.action.still"));
  EXPECT_TRUE(session.Click("characterlab.appearance.tab.saved") && session.Click("characterlab.appearance.save.name"));
  session.Type(L"heroe");
  EXPECT_TRUE(session.Click("characterlab.appearance.save"));
  const fs::path heroeSlot = root / "Content" / "Slots" / "character-gente-heroe.json";
  EXPECT_TRUE(fs::exists(heroeSlot) && app.Probe().Find("characterlab.appearance.save.result").has_value());
  const nlohmann::json heroe = nlohmann::json::parse(RootFixture::Read(heroeSlot), nullptr, false);
  EXPECT_TRUE(heroe.is_object() && heroe["data"]["catalogVersion"] == "1.2.0" && heroe["data"]["slots"]["head"]["partId"] == "blanca");
  EXPECT_FALSE(app.Console().Filtered({AeEditor::LogLevel::Info, "CharacterLab saved the appearance 'heroe' of Gente"}).empty());
  // Repetir el nombre pide confirmar la sustitución.
  EXPECT_TRUE(session.Click("characterlab.appearance.save") && app.Probe().Find("characterlab.appearance.save.replace").has_value());
  EXPECT_TRUE(session.Click("characterlab.appearance.save.replace") && app.Probe().Find("characterlab.appearance.save.result").has_value());
  // Abrirla y aplicarla al primer actor.
  EXPECT_TRUE(session.Click("characterlab.appearance.saved.heroe") && app.Probe().Find("characterlab.appearance.opened.same").has_value());
  EXPECT_TRUE(session.Click("characterlab.appearance.actor.0") && app.Probe().Find("characterlab.appearance.opened.diff").has_value());
  EXPECT_TRUE(session.Click("characterlab.appearance.opened.apply"));
  session.Frames(2);
  EXPECT_TRUE(app.Probe().Find("characterlab.appearance.opened.same").has_value());
  EXPECT_TRUE(Is(lookPixel("guardada-aplicada", 0, "S", 7, 10), 255, 255, 255));
  // La versión people@1.3.0 migra la apariencia guardada al aceptar.
  EXPECT_TRUE(session.Click("characterlab.appearance.tab.accept"));
  scrollLook(true);
  EXPECT_TRUE(session.Click("characterlab.appearance.fallback.head") && session.Click("characterlab.appearance.fallback.head.blanca"));
  scrollLook(true);
  EXPECT_TRUE(session.Click("characterlab.appearance.publish") && session.Click("characterlab.appearance.publish.confirm"));
  session.Frames(4);
  EXPECT_TRUE(bench->Catalog().catalog != nullptr && bench->Catalog().catalog->Identity() == "people@1.3.0");
  scrollLook(false);
  EXPECT_TRUE(session.Click("characterlab.appearance.tab.saved") && session.Click("characterlab.appearance.saved.heroe"));
  EXPECT_TRUE(app.Probe().Find("characterlab.appearance.opened.old").has_value());
  const std::string heroeBefore = RootFixture::Read(heroeSlot);
  EXPECT_TRUE(session.Click("characterlab.appearance.migrate") && app.Probe().Find("characterlab.appearance.migration").has_value());
  EXPECT_TRUE(RootFixture::Read(heroeSlot) == heroeBefore); // proponer no escribe nada
  EXPECT_TRUE(session.Click("characterlab.appearance.migration.accept"));
  session.Frames(2);
  EXPECT_TRUE(app.Probe().Find("characterlab.appearance.migration.result").has_value() && app.Probe().Find("characterlab.appearance.opened.same").has_value());
  const nlohmann::json migrated = nlohmann::json::parse(RootFixture::Read(heroeSlot), nullptr, false);
  EXPECT_TRUE(migrated.is_object() && migrated["data"]["catalogVersion"] == "1.3.0" && migrated["data"]["slots"]["head"]["partId"] == "blanca");
  EXPECT_TRUE(RootFixture::Read(root / "Games" / "Projects" / ".ae-characterlab" / "Gente" / "appearances" / "heroe@1.2.0.json") == heroeBefore);
  EXPECT_TRUE(session.Click("characterlab.appearance.tab.look"));

  // Ficha de la cabeza blanca y su variante MINOR.
  const auto scrollCard = [&](bool bottom) {
    session.Run(
        [bottom] {
          for (ImGuiWindow *window : GImGui->Windows) {
            if (std::string_view(window->Name).find("##part-card") != std::string_view::npos) {
              ImGui::SetScrollY(window, bottom ? 100000.f : 0.f);
            }
          }
        },
        4);
  };
  session.Run([&] { app.ShowPanel(AeCharacterLab::PART_PANEL); }, 4);
  EXPECT_TRUE(session.Click("characterlab.part.choose") && session.Click("characterlab.part.choose.blanca"));
  EXPECT_TRUE(app.Probe().Find("characterlab.part.identity").has_value());
  EXPECT_TRUE(session.Click("characterlab.part.variant.name"));
  session.Type(L"pecas");
  EXPECT_TRUE(session.Click("characterlab.part.variant.add"));
  scrollCard(true);
  EXPECT_TRUE(app.Probe().Find("characterlab.part.dependents").has_value());
  EXPECT_TRUE(session.Click("characterlab.part.publish") && app.Probe().Find("characterlab.part.plan").has_value());
  scrollCard(true);
  EXPECT_TRUE(session.Click("characterlab.part.confirm"));
  session.Frames(4);
  EXPECT_TRUE(bench->Catalog().catalog != nullptr && bench->Catalog().catalog->Identity() == "people@1.4.0");
  if (bench->Catalog().catalog != nullptr && bench->Catalog().catalog->Model().FindPart("blanca") != nullptr) {
    EXPECT_TRUE(bench->Catalog().catalog->Model().FindPart("blanca")->variants == (std::vector<std::string>{"standard", "pecas"}));
  }
  EXPECT_FALSE(app.Console().Filtered({AeEditor::LogLevel::Info, "CharacterLab published a MINOR of the part 'blanca' in people@1.4.0"}).empty());
  scrollCard(true);
  EXPECT_TRUE(session.Click("characterlab.part.edit_art"));
  session.Frames(2);
  EXPECT_TRUE(bench->Sheet() != nullptr && bench->SheetName() == "blanca-2" && app.IsPanelOpen(AeCharacterLab::IMPORT_PANEL));
  if (bench->Sheet() != nullptr) {
    EXPECT_TRUE(bench->Sheet()->Part().id == "blanca" && bench->Sheet()->Cells().size() == 3 && !bench->Sheet()->Trim());
  }
  scrollControls(true);
  EXPECT_TRUE(app.Probe().Find("characterlab.publish.edits").has_value());
  scrollControls(false);
  // De vuelta a Isla, para lo que sigue.
  session.Run([&] { app.ShowPanel(AeCharacterLab::CHARACTERS_PANEL); }, 4);
  EXPECT_TRUE(session.Click("characterlab.project") && session.Click("characterlab.project.Isla"));
  session.Frames(2);

  // Equipo del settler en Isla con el inspector.
  const auto scrollStage = [&](bool bottom) {
    session.Run(
        [bottom] {
          for (ImGuiWindow *window : GImGui->Windows) {
            if (std::string_view(window->Name).find("##appearance-stage") != std::string_view::npos) {
              ImGui::SetScrollY(window, bottom ? 100000.f : 0.f);
            }
          }
        },
        4);
  };
  session.Run([&] { app.ShowPanel(AeCharacterLab::APPEARANCE_PANEL); }, 4);
  scrollLook(false);
  EXPECT_TRUE(session.Click("characterlab.appearance.actor.0") && session.Click("characterlab.appearance.tab.look"));
  EXPECT_TRUE(session.Click("characterlab.appearance.slot.hair.part") && session.Click("characterlab.appearance.slot.hair.part.short02"));
  scrollLook(true);
  EXPECT_TRUE(session.Click("characterlab.appearance.slot.tool.right.part") && session.Click("characterlab.appearance.slot.tool.right.part.lantern01"));
  scrollLook(true);
  EXPECT_TRUE(session.Click("characterlab.appearance.apply"));
  EXPECT_TRUE(session.Click("characterlab.appearance.action") && session.Click("characterlab.appearance.action.walk"));
  EXPECT_TRUE(session.Click("characterlab.appearance.view") && session.Click("characterlab.appearance.view.E"));
  EXPECT_TRUE(session.Click("characterlab.appearance.play") && session.Click("characterlab.appearance.restart"));
  EXPECT_TRUE(session.Click("characterlab.appearance.step") && session.Click("characterlab.appearance.step"));
  EXPECT_TRUE(session.Click("characterlab.appearance.inspect"));
  scrollStage(true);
  EXPECT_TRUE(app.Probe().Find("characterlab.appearance.inspect.socket.hand.right").has_value());
  EXPECT_TRUE(app.Probe().Find("characterlab.appearance.inspect.fragment.lantern01.lantern").has_value());
  scrollStage(false);
  EXPECT_TRUE(session.Click("characterlab.appearance.inspect") && session.Click("characterlab.appearance.play"));

  // Rig nuevo de Isla hecho y publicado en el panel.
  const auto scrollRig = [&](bool bottom) {
    session.Run(
        [bottom] {
          for (ImGuiWindow *window : GImGui->Windows) {
            if (std::string_view(window->Name).find("##rig-controls") != std::string_view::npos) {
              ImGui::SetScrollY(window, bottom ? 100000.f : 0.f);
            }
          }
        },
        4);
  };
  session.Run([&] { app.ShowPanel(AeCharacterLab::RIG_PANEL); }, 4);
  EXPECT_TRUE(session.Click("characterlab.rig.new") && session.Click("characterlab.rig.new.id"));
  session.Type(L"pierna.v1");
  EXPECT_TRUE(session.Click("characterlab.rig.new.create"));
  session.Frames(2);
  EXPECT_TRUE(bench->Rig() != nullptr && fs::exists(AeCharacterLab::RigsFolder(root, "Isla") / "pierna.v1.json"));
  if (bench->Rig() != nullptr) {
    const AeCharacterLab::RigDraft &rig = bench->Rig()->Rig();
    EXPECT_TRUE(rig.id == "pierna.v1" && rig.canvas == (CharacterPoint{64, 64}) && rig.root == (CharacterPoint{32, 63}) && rig.projection == "side-scroller");
    // Esqueleto con rodilla bajo la raíz y pie bajo la rodilla.
    EXPECT_TRUE(session.Click("characterlab.rig.tab.skeleton") && session.Click("characterlab.rig.tree.root") && session.Click("characterlab.rig.socket.name"));
    session.Type(L"rodilla");
    EXPECT_TRUE(session.Click("characterlab.rig.socket.add") && session.Click("characterlab.rig.socket.name"));
    session.Type(L"pie");
    EXPECT_TRUE(session.Click("characterlab.rig.socket.add"));
    EXPECT_TRUE(rig.sockets.size() == 3 && rig.sockets[1].id == "rodilla" && rig.sockets[1].parent == "root" && rig.sockets[2].id == "pie" &&
                rig.sockets[2].parent == "rodilla");
    // El reposo de lado nace con el esqueleto en pie.
    EXPECT_TRUE(session.Click("characterlab.rig.tab.actions") && session.Click("characterlab.rig.action.clip") && session.Click("characterlab.rig.action.clip.idle"));
    EXPECT_TRUE(session.Click("characterlab.rig.action.add") && rig.actions.contains("idle"));
    EXPECT_TRUE(session.Click("characterlab.rig.view.E") && session.Click("characterlab.rig.view.author"));
    const auto foot = [&]() {
      const AeCharacterLab::RigFrames *frames = rig.Pose("idle", CharacterView::E);
      const std::optional<std::size_t> index = rig.SocketIndex("pie");
      return frames != nullptr && index ? (*frames)[0][*index] : CharacterPoint{-1, -1};
    };
    EXPECT_TRUE(rig.Pose("idle", CharacterView::E) != nullptr && rig.Pose("idle", CharacterView::E)->size() == 2 && foot() == (CharacterPoint{32, 47}));
    // Rango lateral de la rodilla de 0 a 150 grados.
    EXPECT_TRUE(session.Click("characterlab.rig.tab.skeleton") && session.Click("characterlab.rig.tree.rodilla"));
    EXPECT_TRUE(session.Click("characterlab.rig.tab.joints") && session.Click("characterlab.rig.joint.add") && rig.joints.size() == 1);
    EXPECT_TRUE(session.Click("characterlab.rig.joint.0.range.E.min"));
    session.Type(L"0");
    EXPECT_TRUE(session.Click("characterlab.rig.joint.0.range.E.max"));
    session.Type(L"150");
    EXPECT_TRUE(session.Click("characterlab.rig.tab.joints")); // soltar el campo cierra el paso
    EXPECT_TRUE((!rig.joints.empty() && rig.joints[0].from == "root" && rig.joints[0].to == "pie" &&
                 rig.joints[0].limits[static_cast<std::size_t>(CharacterView::E)] == std::optional<std::array<double, 2>>(std::array<double, 2>{0.0, 150.0})));
    // Cada campo escrito es un solo paso.
    const auto kneeRange = [&]() {
      return rig.joints.empty() ? std::optional<std::array<double, 2>>() : rig.joints[0].limits[static_cast<std::size_t>(CharacterView::E)];
    };
    EXPECT_TRUE((session.Click("characterlab.rig.undo") && kneeRange() == std::optional<std::array<double, 2>>(std::array<double, 2>{0.0, 180.0})));
    EXPECT_TRUE((session.Click("characterlab.rig.redo") && kneeRange() == std::optional<std::array<double, 2>>(std::array<double, 2>{0.0, 150.0})));
    // A -27 grados el arrastre se frena y avisa.
    const std::optional<AeEditor::UiRect> stage = app.Probe().Find("characterlab.rig.stage");
    const std::optional<AeEditor::UiRect> pie = app.Probe().Find("characterlab.rig.stage.socket.pie");
    EXPECT_TRUE(stage.has_value() && pie.has_value());
    if (stage && pie) {
      const float zoom = (stage->max.x - stage->min.x) / 64.f;
      const ImVec2 from = pie->Center();
      session.Drag(from, [&] { return ImVec2(from.x - 4.f * zoom, from.y); });
      EXPECT_TRUE(foot() == (CharacterPoint{32, 47}) && app.Probe().Find("characterlab.rig.stage.problem").has_value());
      // A 27 grados entra en el rango, en un paso.
      session.Drag(from, [&] { return ImVec2(from.x + 4.f * zoom, from.y); });
      EXPECT_TRUE(foot() == (CharacterPoint{36, 47}) && !app.Probe().Find("characterlab.rig.stage.problem").has_value());
      EXPECT_TRUE(session.Click("characterlab.rig.undo") && foot() == (CharacterPoint{32, 47}));
      EXPECT_TRUE(session.Click("characterlab.rig.redo") && foot() == (CharacterPoint{36, 47}));
    }
    // Borrador en la raíz, validado aparte y publicado.
    session.Frames(150);
    EXPECT_TRUE(!bench->RigDirty() && AeCharacterLab::LoadRigDraft(AeCharacterLab::RigsFolder(root, "Isla"), "pierna.v1", problem).has_value());
    EXPECT_TRUE(session.Click("characterlab.rig.tab.publish") && session.Click("characterlab.rig.validate"));
    EXPECT_TRUE(app.Probe().Find("characterlab.rig.valid").has_value());
    EXPECT_TRUE(session.Click("characterlab.rig.publish") && app.Probe().Find("characterlab.rig.plan").has_value());
    scrollRig(true);
    EXPECT_TRUE(session.Click("characterlab.rig.confirm"));
    session.Frames(4);
    const std::shared_ptr<const CharacterCatalog2D> published = bench->Catalog().catalog;
    EXPECT_TRUE(published != nullptr && published->Identity() == "fixture-a@1.2.0" && published->FindRig("pierna.v1") != nullptr &&
                published->FindRig("pierna.v1")->joints.size() == 1);
    EXPECT_FALSE(app.Console().Filtered({AeEditor::LogLevel::Info, "CharacterLab published the rig 'pierna.v1' in fixture-a@1.2.0 and Isla now uses it"}).empty());
    scrollRig(false);
  }

  // Une la linterna al cuerpo y marca la unión abierta.
  const auto reveal = [&](const char *window, const std::string &probe) {
    const auto scrollTo = [&](float scroll) {
      session.Run(
          [window, scroll] {
            for (ImGuiWindow *candidate : GImGui->Windows) {
              if (std::string_view(candidate->Name).find(window) != std::string_view::npos) {
                ImGui::SetScrollY(candidate, scroll);
              }
            }
          },
          3);
    };
    for (int step = 0; step < 80; ++step) {
      const float scroll = static_cast<float>(step) * 100.f;
      scrollTo(scroll);
      if (app.Probe().Find(probe)) {
        scrollTo(scroll + 50.f);
        return app.Probe().Find(probe).has_value();
      }
    }
    return false;
  };
  session.Run([&] { app.ShowPanel(AeCharacterLab::PART_PANEL); }, 4);
  scrollCard(false);
  EXPECT_TRUE(session.Click("characterlab.part.choose") && session.Click("characterlab.part.choose.lantern01"));
  EXPECT_TRUE(reveal("##part-card", "characterlab.part.fragment.lantern") && session.Click("characterlab.part.fragment.lantern"));
  session.Frames(2);
  EXPECT_TRUE(reveal("##part-card", "characterlab.part.fragment.lantern.union") && session.Click("characterlab.part.fragment.lantern.union") &&
              session.Click("characterlab.part.fragment.lantern.union.to.body"));
  EXPECT_TRUE(session.Click("characterlab.part.fragment.lantern.union.add"));
  scrollCard(true);
  EXPECT_TRUE(session.Click("characterlab.part.publish") && app.Probe().Find("characterlab.part.plan").has_value());
  scrollCard(true);
  EXPECT_TRUE(session.Click("characterlab.part.confirm"));
  session.Frames(4);
  {
    const std::shared_ptr<const CharacterCatalog2D> joined = bench->Catalog().catalog;
    const CharacterPart2D *lantern = joined != nullptr ? joined->FindArt("lantern01") : nullptr;
    EXPECT_TRUE(joined != nullptr && joined->Identity() == "fixture-a@1.2.1" && lantern != nullptr && !lantern->regions.empty() && lantern->regions[0].ends.size() == 1 &&
                lantern->regions[0].ends[0].first == "body");
  }
  session.Run([&] { app.ShowPanel(AeCharacterLab::RIG_PANEL); }, 4);
  EXPECT_TRUE(session.Click("characterlab.rig.choose") && session.Click("characterlab.rig.choose.small.v1"));
  session.Frames(2);
  EXPECT_TRUE(bench->Rig() != nullptr && bench->Rig()->Rig().id == "small.v1");
  if (bench->Rig() != nullptr && bench->Rig()->Rig().id == "small.v1") {
    // La linterna cuelga de la mano y el motor la compone.
    EXPECT_TRUE(session.Click("characterlab.rig.tab.skeleton") && session.Click("characterlab.rig.tree.hand.right") &&
                app.Probe().Find("characterlab.rig.socket.fragments").has_value());
    EXPECT_TRUE(session.Click("characterlab.rig.stage.pieces") && app.Probe().Find("characterlab.rig.stage.pieces.note").has_value() &&
                !app.Probe().Find("characterlab.rig.stage.composed").has_value());
    EXPECT_TRUE(session.Click("characterlab.rig.stage.pieces.validate"));
    session.Frames(2);
    EXPECT_TRUE(bench->RigCheckCurrent() && app.Probe().Find("characterlab.rig.stage.composed").has_value() &&
                !app.Probe().Find("characterlab.rig.stage.pieces.note").has_value());
    // Alejar la mano abre la unión y se avisa.
    const std::optional<AeEditor::UiRect> stage = app.Probe().Find("characterlab.rig.stage");
    const std::optional<AeEditor::UiRect> hand = app.Probe().Find("characterlab.rig.stage.socket.hand.right");
    EXPECT_TRUE(stage.has_value() && hand.has_value() && !app.Probe().Find("characterlab.rig.stage.union.body").has_value());
    if (stage && hand) {
      const float zoom = (stage->max.x - stage->min.x) / 48.f;
      const ImVec2 from = hand->Center();
      session.Drag(from, [&] { return ImVec2(from.x + 4.f * zoom, from.y); });
      const std::vector<AeCharacterLab::OpenUnion> open = AeCharacterLab::OpenUnions(bench->Rig()->Rig(), *bench->Catalog().catalog);
      EXPECT_TRUE(open.size() == 1 && open.front().part == "lantern01" && open.front().socket == "body" && open.front().gap == 4);
      EXPECT_TRUE(app.Probe().Find("characterlab.rig.stage.union.body").has_value());
      // Si el rig cambió, las piezas se ocultan hasta validar.
      EXPECT_TRUE(!bench->RigCheckCurrent() && !app.Probe().Find("characterlab.rig.stage.composed").has_value() &&
                  app.Probe().Find("characterlab.rig.stage.pieces.note").has_value());
      EXPECT_TRUE(session.Click("characterlab.rig.tab.joints"));
      scrollRig(true);
      EXPECT_TRUE(app.Probe().Find("characterlab.rig.unions.open").has_value());
      scrollRig(false);
      EXPECT_TRUE(session.Click("characterlab.rig.undo"));
      EXPECT_TRUE(AeCharacterLab::OpenUnions(bench->Rig()->Rig(), *bench->Catalog().catalog).empty() &&
                  !app.Probe().Find("characterlab.rig.stage.union.body").has_value());
    }
    EXPECT_TRUE(session.Click("characterlab.rig.stage.pieces"));

    // Guarda small.v1 como plantilla y la aplica al scout.
    EXPECT_TRUE(session.Click("characterlab.rig.tab.publish"));
    scrollRig(true);
    EXPECT_TRUE(session.Click("characterlab.rig.template.id"));
    session.Type(L"humano.base");
    EXPECT_TRUE(session.Click("characterlab.rig.template.save"));
    scrollRig(true);
    EXPECT_TRUE(app.Probe().Find("characterlab.rig.template.plan").has_value() && session.Click("characterlab.rig.template.confirm"));
    session.Frames(4);
    scrollRig(false);
    {
      const std::shared_ptr<const CharacterCatalog2D> saved = bench->Catalog().catalog;
      EXPECT_TRUE(saved != nullptr && saved->Identity() == "fixture-a@1.3.0" && saved->FindRigTemplate("humano.base") != nullptr &&
                  saved->FindRigTemplate("humano.base")->rig.sockets.size() == 4);
    }
    EXPECT_FALSE(app.Console().Filtered({AeEditor::LogLevel::Info, "CharacterLab published the rig template 'humano.base' in fixture-a@1.3.0 and Isla now uses it"}).empty());
    EXPECT_TRUE(session.Click("characterlab.rig.library") && app.Probe().Find("characterlab.rig.library.template.humano.base").has_value());
    EXPECT_TRUE(session.Click("characterlab.rig.library.rig"));
    session.Type(L"scout.humano");
    EXPECT_TRUE(session.Click("characterlab.rig.library.definition") && session.Click("characterlab.rig.library.definition.scout"));
    EXPECT_TRUE(session.Click("characterlab.rig.library.apply") && app.Probe().Find("characterlab.rig.library.plan").has_value());
    EXPECT_TRUE(session.Click("characterlab.rig.library.confirm"));
    session.Frames(4);
    {
      const std::shared_ptr<const CharacterCatalog2D> applied = bench->Catalog().catalog;
      const CharacterRig2D *rig = applied != nullptr ? applied->RigOf("scout") : nullptr;
      EXPECT_TRUE(applied != nullptr && applied->Identity() == "fixture-a@1.4.0" && rig != nullptr && rig->id == "scout.humano" && rig->templateId == "humano.base");
    }
    EXPECT_TRUE(app.Probe().Find("characterlab.rig.library.derived").has_value() && session.Click("characterlab.rig.library"));

    // Línea de tiempo de caminar en su pestaña.
    scrollRig(false);
    EXPECT_TRUE(session.Click("characterlab.rig.stage.action") && session.Click("characterlab.rig.stage.action.walk"));
    EXPECT_TRUE(session.Click("characterlab.rig.tab.timeline"));
    session.Frames(2);
    EXPECT_TRUE(app.Probe().Find("characterlab.rig.timeline.clip").has_value() && bench->Rig() != nullptr && bench->Rig()->Rig().id == "small.v1" &&
                bench->Rig()->Rig().clips.empty());
    if (bench->Rig() != nullptr) {
      const AeCharacterLab::RigDraft &rig = bench->Rig()->Rig();
      const auto walk = [&]() { return rig.clips.contains("walk") ? rig.clips.at("walk") : CharacterClip2D{}; };
      EXPECT_TRUE(session.Click("characterlab.rig.timeline.frame.2") && session.Click("characterlab.rig.timeline.duplicate"));
      EXPECT_TRUE(walk().frames == 9 && walk().marks.size() == 2 && walk().marks[0].frame == 3 && walk().marks[1].frame == 7 &&
                  rig.frameSources.contains("walk") && rig.frameSources.at("walk") == (std::vector<int>{0, 1, 1, 2, 3, 4, 5, 6, 7}));
      EXPECT_TRUE(reveal("##rig-controls", "characterlab.rig.timeline.mark.name") && session.Click("characterlab.rig.timeline.mark.name"));
      session.Type(L"paso");
      EXPECT_TRUE(session.Click("characterlab.rig.timeline.mark.add"));
      EXPECT_TRUE(walk().marks.size() == 3 && walk().marks[0].frame == 2 && walk().marks[0].id == "paso");
      scrollRig(false);
      EXPECT_TRUE(session.Click("characterlab.rig.timeline.remove"));
      EXPECT_TRUE(walk().frames == 8 && walk().marks.size() == 2 && walk().marks[0].frame == 2 && walk().marks[0].id == "step" &&
                  rig.frameSources.at("walk") == (std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7}));
      // Fija el dibujo de la linterna en todos los cuadros.
      EXPECT_TRUE(reveal("##rig-controls", "characterlab.rig.timeline.piece.lantern01.lantern.all") && session.Click("characterlab.rig.timeline.piece.lantern01.lantern.all"));
      EXPECT_TRUE(rig.pieces.size() == 1 && rig.pieces.begin()->first.starts_with("lantern01/lantern/walk/") && rig.pieces.begin()->second.size() == 8);
      EXPECT_TRUE(session.Click("characterlab.rig.undo") && rig.pieces.empty() && walk().frames == 8);
      // Escribir 12 fps es un solo paso.
      scrollRig(false);
      EXPECT_TRUE(session.Click("characterlab.rig.timeline.fps"));
      session.Type(L"12");
      EXPECT_TRUE(session.Click("characterlab.rig.tab.timeline")); // soltar el campo cierra el paso
      EXPECT_TRUE(walk().fps == 12.f && walk().frames == 8);
      // Reproducir muestra las marcas que cruza.
      EXPECT_TRUE(app.Probe().Find("characterlab.rig.stage.frame.3").has_value() && !app.Probe().Find("characterlab.rig.stage.playing").has_value());
      EXPECT_TRUE(session.Click("characterlab.rig.stage.play") && app.Probe().Find("characterlab.rig.stage.playing").has_value());
      // A 12 fps da más de una vuelta por segundo.
      bool moved = false;
      for (int tick = 0; tick < 12; ++tick) {
        session.Frames(5);
        moved = moved || !app.Probe().Find("characterlab.rig.stage.frame.3").has_value();
      }
      EXPECT_TRUE(moved && app.Probe().Find("characterlab.rig.stage.playing").has_value());
      EXPECT_TRUE(reveal("##rig-controls", "characterlab.rig.timeline.emitted"));
      EXPECT_TRUE(session.Click("characterlab.rig.stage.play") && !app.Probe().Find("characterlab.rig.stage.playing").has_value());
      // Avanza y retrocede cuadro a cuadro en pausa.
      {
        int shown = 0;
        for (int f = 1; f <= 8; ++f) {
          shown = app.Probe().Find("characterlab.rig.stage.frame." + std::to_string(f)) ? f : shown;
        }
        EXPECT_TRUE(shown >= 1 && session.Click("characterlab.rig.stage.next") &&
                    app.Probe().Find("characterlab.rig.stage.frame." + std::to_string(shown % 8 + 1)).has_value());
        EXPECT_TRUE(session.Click("characterlab.rig.stage.prev") && app.Probe().Find("characterlab.rig.stage.frame." + std::to_string(shown)).has_value());
      }
      // Hoja de contacto de caminar en el escenario.
      EXPECT_TRUE(reveal("##rig-controls", "characterlab.rig.timeline.review.export") && session.Click("characterlab.rig.timeline.review.export"));
      session.Frames(2);
      EXPECT_TRUE(reveal("##rig-controls", "characterlab.rig.timeline.review.file"));
      {
        bool exported = false;
        std::error_code error;
        for (const fs::directory_entry &entry : fs::directory_iterator(AeCharacterLab::ExportsFolder(root, "Isla") / "review", error)) {
          const std::string name = entry.path().filename().string();
          exported = exported || (name.starts_with("settler.walk.") && name.ends_with(".x4.png") && entry.file_size() > 100);
        }
        EXPECT_TRUE(exported);
      }
      // Cambiar solo la frecuencia se publica como PATCH.
      scrollRig(false);
      EXPECT_TRUE(session.Click("characterlab.rig.tab.publish") && session.Click("characterlab.rig.validate"));
      session.Frames(2);
      EXPECT_TRUE(app.Probe().Find("characterlab.rig.valid").has_value() && session.Click("characterlab.rig.publish"));
      scrollRig(true);
      EXPECT_TRUE(app.Probe().Find("characterlab.rig.plan").has_value() && session.Click("characterlab.rig.confirm"));
      session.Frames(4);
      scrollRig(false);
      {
        const std::shared_ptr<const CharacterCatalog2D> published = bench->Catalog().catalog;
        const CharacterClip2D *clip = published != nullptr ? published->FindClip("walk") : nullptr;
        EXPECT_TRUE(published != nullptr && published->Identity() == "fixture-a@1.4.1" && clip != nullptr && clip->fps == 12.f && clip->frames == 8 && clip->marks.size() == 2);
        EXPECT_TRUE(bench->Rig() != nullptr && bench->Rig()->Rig().clips.empty() && bench->Rig()->Rig().frameSources.empty());
      }

      // Plantilla de clip, paquete compartido y copia en Gente.
      const auto seen = [&](const char *probe) { return app.Probe().Find(probe).has_value(); };
      EXPECT_TRUE(session.Click("characterlab.rig.tab.timeline"));
      session.Frames(2);
      EXPECT_TRUE(reveal("##rig-controls", "characterlab.rig.timeline.template.id") && session.Click("characterlab.rig.timeline.template.id"));
      session.Type(L"andar.base");
      EXPECT_TRUE(reveal("##rig-controls", "characterlab.rig.timeline.template.save") && session.Click("characterlab.rig.timeline.template.save"));
      session.Frames(2);
      EXPECT_TRUE(reveal("##rig-controls", "characterlab.rig.timeline.template.plan"));
      EXPECT_TRUE(reveal("##rig-controls", "characterlab.rig.timeline.template.confirm") && session.Click("characterlab.rig.timeline.template.confirm"));
      session.Frames(4);
      {
        const std::shared_ptr<const CharacterCatalog2D> saved = bench->Catalog().catalog;
        const CharacterClipTemplate2D *base = saved != nullptr ? saved->FindClipTemplate("andar.base") : nullptr;
        EXPECT_TRUE(saved != nullptr && saved->Identity() == "fixture-a@1.5.0" && base != nullptr && base->clip.frames == 8 && base->clip.fps == 12.f &&
                    base->sockets.size() == 4 && base->clip.marks.size() == 2);
      }
      EXPECT_FALSE(app.Console().Filtered({AeEditor::LogLevel::Info, "CharacterLab published the clip template 'andar.base' in fixture-a@1.5.0 and Isla now uses it"}).empty());
      // Deriva una acción desde la plantilla.
      scrollRig(false);
      EXPECT_TRUE(session.Click("characterlab.rig.tab.actions"));
      session.Frames(2);
      EXPECT_TRUE(reveal("##rig-controls", "characterlab.rig.action.name") && session.Click("characterlab.rig.action.name"));
      session.Type(L"paseo");
      EXPECT_TRUE(reveal("##rig-controls", "characterlab.rig.action.template") && session.Click("characterlab.rig.action.template") &&
                  session.Click("characterlab.rig.action.template.andar.base"));
      EXPECT_TRUE(reveal("##rig-controls", "characterlab.rig.action.derive") && session.Click("characterlab.rig.action.derive"));
      session.Frames(2);
      EXPECT_TRUE(rig.actions.contains("paseo") && rig.actions.at("paseo") == "paseo" && rig.clips.contains("paseo") && rig.clips.at("paseo").templateId == "andar.base" &&
                  rig.clips.at("paseo").templateVersion == "fixture-a@1.5.0" && rig.clips.at("paseo").frames == 8 && rig.Pose("paseo", CharacterView::E) != nullptr &&
                  rig.Pose("paseo", CharacterView::E)->size() == 8);
      scrollRig(false); // las pestañas están arriba de la columna
      EXPECT_TRUE(session.Click("characterlab.rig.tab.timeline"));
      session.Frames(2);
      EXPECT_TRUE(reveal("##rig-controls", "characterlab.rig.timeline.derived"));
      scrollRig(false);
      EXPECT_TRUE(session.Click("characterlab.rig.undo") && !rig.actions.contains("paseo") && !rig.clips.contains("paseo"));

      // La Biblioteca filtra por tipo y búsqueda.
      session.Run([&] { app.ShowPanel(AeCharacterLab::LIBRARY_PANEL); }, 4);
      EXPECT_TRUE(seen("characterlab.library.packages") && seen("characterlab.library.count"));
      EXPECT_TRUE(session.Click("characterlab.library.kind") && session.Click("characterlab.library.kind.clip"));
      session.Frames(2);
      EXPECT_TRUE(seen("characterlab.library.item.clip.own.andar.base") && !seen("characterlab.library.item.rig.own.humano.base"));
      EXPECT_TRUE(session.Click("characterlab.library.kind") && session.Click("characterlab.library.kind.all"));
      session.Frames(2);
      EXPECT_TRUE(reveal("##library-list", "characterlab.library.item.anatomy.fixture-common.hat01") && session.Click("characterlab.library.item.anatomy.fixture-common.hat01"));
      session.Frames(2);
      EXPECT_TRUE(seen("characterlab.library.detail") && seen("characterlab.library.preview") && seen("characterlab.library.imported") && !seen("characterlab.library.import"));
      EXPECT_TRUE(session.Click("characterlab.library.search"));
      session.Type(L"base");
      session.Frames(2);
      EXPECT_TRUE(seen("characterlab.library.item.clip.own.andar.base") && seen("characterlab.library.item.rig.own.humano.base") &&
                  !seen("characterlab.library.item.anatomy.fixture-common.hat01"));
      EXPECT_TRUE(session.Click("characterlab.library.item.clip.own.andar.base"));
      session.Frames(2);
      EXPECT_TRUE(seen("characterlab.library.detail") && seen("characterlab.library.preview") && session.Click("characterlab.library.pack"));
      EXPECT_TRUE(session.Click("characterlab.library.item.rig.own.humano.base"));
      session.Frames(2);
      EXPECT_TRUE(seen("characterlab.library.detail") && seen("characterlab.library.preview") && session.Click("characterlab.library.pack"));
      // Publica el paquete sin tocar el catálogo de Isla.
      EXPECT_TRUE(reveal("##library-detail", "characterlab.library.package") && session.Click("characterlab.library.package"));
      session.Frames(2);
      EXPECT_TRUE(reveal("##library-detail", "characterlab.library.package.id") && session.Click("characterlab.library.package.id"));
      session.Type(L"isla-kit");
      EXPECT_TRUE(reveal("##library-detail", "characterlab.library.package.owner") && session.Click("characterlab.library.package.owner"));
      session.Type(L"IslaKit");
      EXPECT_TRUE(reveal("##library-detail", "characterlab.library.package.prepare") && session.Click("characterlab.library.package.prepare"));
      session.Frames(2);
      EXPECT_TRUE(reveal("##library-detail", "characterlab.library.package.plan"));
      EXPECT_TRUE(reveal("##library-detail", "characterlab.library.package.confirm") && session.Click("characterlab.library.package.confirm"));
      session.Frames(4);
      EXPECT_TRUE(reveal("##library-detail", "characterlab.library.package.result"));
      {
        const AeCharacterLab::SharedPackage *kit = bench->Package("isla-kit");
        EXPECT_TRUE(kit != nullptr && kit->reference.catalogVersion == "1.0.0" && kit->catalog != nullptr && kit->catalog->Shared() &&
                    kit->catalog->FindClipTemplate("andar.base") != nullptr && kit->catalog->FindRigTemplate("humano.base") != nullptr &&
                    fs::exists(root / "Content" / "Characters" / "IslaKit" / "1.0.0" / "catalog.json"));
        EXPECT_TRUE(bench->Catalog().catalog != nullptr && bench->Catalog().catalog->Identity() == "fixture-a@1.5.0");
      }
      EXPECT_FALSE(app.Console().Filtered({AeEditor::LogLevel::Info, "CharacterLab published the shared package isla-kit@1.0.0 with 0 parts and 2 templates from Isla"}).empty());

      // Gente copia la plantilla del paquete a su catálogo.
      session.Run([&] { app.ShowPanel(AeCharacterLab::CHARACTERS_PANEL); }, 4);
      EXPECT_TRUE(session.Click("characterlab.project") && session.Click("characterlab.project.Gente"));
      session.Frames(2);
      EXPECT_TRUE(bench->Selected() != nullptr && bench->Selected()->id == "Gente" && bench->Catalog().catalog != nullptr &&
                  bench->Catalog().catalog->Identity() == "people@1.4.0");
      session.Run([&] { app.ShowPanel(AeCharacterLab::LIBRARY_PANEL); }, 4);
      EXPECT_TRUE(seen("characterlab.library.item.clip.isla-kit.andar.base") && session.Click("characterlab.library.item.clip.isla-kit.andar.base"));
      session.Frames(2);
      EXPECT_TRUE(seen("characterlab.library.detail") && seen("characterlab.library.preview") && session.Click("characterlab.library.copy"));
      session.Frames(2);
      EXPECT_TRUE(reveal("##library-detail", "characterlab.library.plan"));
      EXPECT_TRUE(reveal("##library-detail", "characterlab.library.insert.confirm") && session.Click("characterlab.library.insert.confirm"));
      session.Frames(4);
      {
        const std::shared_ptr<const CharacterCatalog2D> copied = bench->Catalog().catalog;
        const CharacterClipTemplate2D *base = copied != nullptr ? copied->FindClipTemplate("andar.base") : nullptr;
        EXPECT_TRUE(copied != nullptr && copied->Identity() == "people@1.5.0" && base != nullptr && base->clip.frames == 8 && base->sources.size() == 1 &&
                    base->sources[0].path == "isla-kit@1.0.0/cliptemplates/andar.base.json");
      }
      EXPECT_FALSE(app.Console().Filtered({AeEditor::LogLevel::Info, "CharacterLab copied the template 'andar.base' of isla-kit@1.0.0 to people@1.5.0 and Gente now uses it"}).empty());
      session.Run(
          [] {
            for (ImGuiWindow *candidate : GImGui->Windows) {
              if (std::string_view(candidate->Name).find("##library-detail") != std::string_view::npos) {
                ImGui::SetScrollY(candidate, 0.f);
              }
            }
          },
          3);
      EXPECT_TRUE(seen("characterlab.library.present") && !seen("characterlab.library.copy"));
      // Y de vuelta a Isla, para lo que sigue.
      session.Run([&] { app.ShowPanel(AeCharacterLab::CHARACTERS_PANEL); }, 4);
      EXPECT_TRUE(session.Click("characterlab.project") && session.Click("characterlab.project.Isla"));
      session.Frames(2);
      EXPECT_TRUE(bench->Selected() != nullptr && bench->Selected()->id == "Isla");
    }
  }
  // Proyección del torso y variante de ocho direcciones.
  session.Run([&] { app.ShowPanel(AeCharacterLab::PART_PANEL); }, 4);
  scrollCard(false);
  EXPECT_TRUE(session.Click("characterlab.part.choose") && session.Click("characterlab.part.choose.linen01"));
  session.Frames(2);
  EXPECT_TRUE(reveal("##part-card", "characterlab.part.projection") && session.Click("characterlab.part.projection") &&
              session.Click("characterlab.part.projection.topdown"));
  scrollCard(true);
  EXPECT_TRUE(session.Click("characterlab.part.publish") && app.Probe().Find("characterlab.part.plan").has_value());
  scrollCard(true);
  EXPECT_TRUE(session.Click("characterlab.part.confirm"));
  session.Frames(4);
  {
    const std::shared_ptr<const CharacterCatalog2D> drawn = bench->Catalog().catalog;
    EXPECT_TRUE(drawn != nullptr && drawn->Identity() == "fixture-a@1.5.1" && drawn->FindArt("linen01") != nullptr && drawn->FindArt("linen01")->projection == "topdown" &&
                drawn->FindArt("face01") != nullptr && drawn->FindArt("face01")->projection.empty());
  }
  session.Run([&] { app.ShowPanel(AeCharacterLab::APPEARANCE_PANEL); }, 4);
  session.Run(
      [] {
        for (ImGuiWindow *candidate : GImGui->Windows) {
          if (std::string_view(candidate->Name).find("##appearance-controls") != std::string_view::npos) {
            ImGui::SetScrollY(candidate, 0.f);
          }
        }
      },
      3);
  EXPECT_TRUE(session.Click("characterlab.appearance.definition") && session.Click("characterlab.appearance.definition.settler"));
  session.Frames(2);
  EXPECT_TRUE(session.Click("characterlab.appearance.variant"));
  session.Frames(2);
  EXPECT_TRUE(reveal("##appearance-controls", "characterlab.appearance.variant.id") && session.Click("characterlab.appearance.variant.id"));
  session.Type(L"settler.ocho");
  EXPECT_TRUE(reveal("##appearance-controls", "characterlab.appearance.variant.rig") && session.Click("characterlab.appearance.variant.rig") &&
              session.Click("characterlab.appearance.variant.rig.small8.v1"));
  EXPECT_TRUE(reveal("##appearance-controls", "characterlab.appearance.variant.prepare") && session.Click("characterlab.appearance.variant.prepare"));
  session.Frames(2);
  EXPECT_TRUE(reveal("##appearance-controls", "characterlab.appearance.variant.plan"));
  EXPECT_TRUE(reveal("##appearance-controls", "characterlab.appearance.variant.confirm") && session.Click("characterlab.appearance.variant.confirm"));
  session.Frames(4);
  {
    const std::shared_ptr<const CharacterCatalog2D> varied = bench->Catalog().catalog;
    const CharacterDefinition *eight = varied != nullptr ? varied->Model().FindDefinition("settler.ocho") : nullptr;
    const CharacterRig2D *rig = varied != nullptr ? varied->RigOf("settler.ocho") : nullptr;
    EXPECT_TRUE(varied != nullptr && varied->Identity() == "fixture-a@1.6.0" && eight != nullptr && eight->family == "human.small" && eight->slots.size() == 5 &&
                rig != nullptr && rig->id == "small8.v1");
    if (eight != nullptr && eight->slots.size() == 5) {
      // Solo el torso con proyección entra en su slot.
      EXPECT_TRUE(eight->slots[0].id == "torso" && eight->slots[0].required && eight->slots[0].fallback == "linen01" &&
                  eight->slots[0].accepts == (std::vector<std::string>{"linen01"}) && eight->slots[1].accepts.empty() && !eight->slots[1].required);
    }
  }
  EXPECT_FALSE(app.Console().Filtered({AeEditor::LogLevel::Info, "CharacterLab published the definition 'settler.ocho' in fixture-a@1.6.0 and Isla now uses it"}).empty());
  EXPECT_TRUE(reveal("##appearance-controls", "characterlab.appearance.variant.result"));

  // Y el dibujo de Isla, para lo que sigue.
  session.Run([&] { app.ShowPanel(AeCharacterLab::CHARACTERS_PANEL); }, 4);
  EXPECT_TRUE(session.Click("characterlab.drawing.Cabeza") && bench->Document() != nullptr && bench->DrawingName() == "Cabeza");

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
  EXPECT_TRUE(bench->Document() == nullptr && bench->Sheet() == nullptr && bench->Rig() == nullptr && bench->Projects().empty());
  EXPECT_TRUE(fs::exists(AeCharacterLab::ImportsFolder(root, "Isla") / "Ficha.json") && fs::exists(AeCharacterLab::ImportsFolder(root, "Isla") / "Ficha.png"));
  saved = AeCharacterLab::LoadDrawing(drawing, problem);
  EXPECT_TRUE(saved && saved->Composite().At(2, 0) == RED);
  EXPECT_TRUE(saved && saved->Composite().At(12, 2) == (AeCharacterLab::Rgba{0, 200, 0, 255}) && saved->Composite().At(2, 2) != (AeCharacterLab::Rgba{0, 200, 0, 255}));
  EXPECT_TRUE(session.Close());
  return TestSupport::Result();
}
