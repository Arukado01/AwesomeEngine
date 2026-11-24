// Fábrica de piezas (5B.5, 04 §9 y §16): la pieza por capas del dibujo, con su orden en los fragmentos y en la composición (FAB-03);
// la vista ensamblada con las otras piezas de la definición activa, con variante y canal tintable (FAB-02); y todo lo hecho reabierto
// en otra sesión de autoría con los mismos bytes (FAB-04).
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/ImportFile.h"
#include "CharacterLab/Palette.h"
#include "CharacterLab/Publish.h"
#include "CharacterLab/Workbench.h"
#include "Graphics/Characters/CharacterSprite2D.h"
#include "Managers/AnimationManager.h"
#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Project.h"
#include "RootFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"
#include "Utils/Sha256.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using namespace AeCharacterLab;
  using OrderedJson = nlohmann::ordered_json;

  constexpr Rgba ORANGE{200, 120, 0, 255};
  constexpr Rgba GREEN{40, 160, 60, 255};
  constexpr Rgba BLUE{40, 80, 200, 255};
  constexpr Rgba GREY{90, 90, 90, 255};
  constexpr Rgba BLACK{0, 0, 0, 255};
  constexpr Rgba RED{200, 30, 30, 255};
  constexpr Rgba SKIN{230, 230, 230, 255};
  const AeProject::CharacterCatalogRef PEOPLE{"people", "1.0.0", "Characters/People/1.0.0/catalog.json"};

  bool Contains(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

  void Fill(Bitmap &image, int x0, int y0, int x1, int y1, Rgba color) {
    for (int y = y0; y <= y1; ++y) {
      for (int x = x0; x <= x1; ++x) {
        image.Set(x, y, color);
      }
    }
  }

  // Pinta un rectángulo en la capa activa, un paso del historial.
  bool PaintRect(DrawingDocument &document, int x0, int y0, int x1, int y1, Rgba color) {
    std::vector<Point> points;
    for (int y = y0; y <= y1; ++y) {
      for (int x = x0; x <= x1; ++x) {
        points.push_back({x, y});
      }
    }
    return document.PaintPoints(points, color);
  }

  // El catálogo del juego: un rig de persona con torso y cabeza, dos acciones de un cuadro dibujadas en S y una definición con un slot
  // por capa. Cuatro piezas: body0 y head0, que la definición usa; bandana, una cabeza para el mismo rig que solo dibuja «still»; y casco,
  // una cabeza de otro rig.
  void WritePeopleCatalog(const fs::path &content) {
    const fs::path folder = content / "Characters" / "People" / "1.0.0";
    Bitmap base(32, 16);
    Fill(base, 0, 0, 7, 9, GREY);
    Fill(base, 8, 0, 13, 5, ORANGE);
    Fill(base, 16, 0, 21, 2, RED);
    const std::string page = PngBytes(base).value_or("");
    RootFixture::Write(content / "Textures" / "People" / "1.0.0" / "base.png", page);
    RootFixture::Write(folder / "rigs" / "person.v1.json",
                       R"({"rigId": "person.v1", "revision": 1, "projection": "topdown", "scale": 1, "canvas": [16, 24], "root": [8, 23], "directions": 4,
  "hysteresis": 0, "sockets": [{"socketId": "hips"}, {"socketId": "neck"}], "layers": ["torso", "head"], "order": {"S": ["torso", "head"]},
  "actions": {"still": "still", "wave": "wave"},
  "poses": {"still": {"S": [{"hips": [8, 23], "neck": [8, 12]}]}, "wave": {"S": [{"hips": [8, 23], "neck": [8, 11]}]}},
  "fallbacks": [{"view": "N", "from": "S", "operation": "use"}, {"view": "E", "from": "S", "operation": "use"}, {"view": "W", "from": "S", "operation": "use"}]}
)");
    RootFixture::Write(folder / "clips" / "still.json", R"({"clipId": "still", "frames": 1, "fps": 1, "mode": "loop", "mirror": false, "entryMarks": [], "marks": []}
)");
    RootFixture::Write(folder / "clips" / "wave.json", R"({"clipId": "wave", "frames": 1, "fps": 1, "mode": "loop", "mirror": false, "entryMarks": [], "marks": []}
)");
    RootFixture::Write(folder / "parts" / "body0.json", R"({"partId": "body0", "slot": "torso", "families": ["people"], "variants": ["standard"], "channels": [],
  "visibilityEditable": false, "representations": {"2d": {"mirror": false, "hides": [],
  "regions": {"body0.s": {"page": "base", "rect": [0, 0, 8, 10], "pivot": [4, 9]}},
  "fragments": [{"fragmentId": "body", "layer": "torso", "socket": "hips", "poses": {"still": {"S": ["body0.s"]}, "wave": {"S": ["body0.s"]}}}]}}}
)");
    RootFixture::Write(folder / "parts" / "head0.json", R"({"partId": "head0", "slot": "head", "families": ["people"], "variants": ["standard"], "channels": [],
  "visibilityEditable": false, "representations": {"2d": {"mirror": false, "hides": [],
  "regions": {"head0.s": {"page": "base", "rect": [8, 0, 6, 6], "pivot": [3, 5]}},
  "fragments": [{"fragmentId": "head", "layer": "head", "socket": "neck", "poses": {"still": {"S": ["head0.s"]}, "wave": {"S": ["head0.s"]}}}]}}}
)");
    RootFixture::Write(folder / "parts" / "bandana.json", R"({"partId": "bandana", "slot": "head", "families": ["people"], "variants": ["standard"], "channels": [],
  "visibilityEditable": false, "representations": {"2d": {"mirror": false, "hides": [],
  "regions": {"bandana.s": {"page": "base", "rect": [16, 0, 6, 3], "pivot": [3, 2]}},
  "fragments": [{"fragmentId": "bandana", "layer": "head", "socket": "neck", "poses": {"still": {"S": ["bandana.s"]}}}]}}}
)");
    // Una cabeza de la misma familia dibujada para otro rig (su capa «hat» no está en person.v1): la vista ensamblada no la elige.
    RootFixture::Write(folder / "parts" / "casco.json", R"({"partId": "casco", "slot": "head", "families": ["people"], "variants": ["standard"], "channels": [],
  "visibilityEditable": false, "representations": {"2d": {"mirror": false, "hides": [],
  "regions": {"casco.s": {"page": "base", "rect": [16, 0, 6, 3], "pivot": [3, 2]}},
  "fragments": [{"fragmentId": "casco", "layer": "hat", "socket": "top", "poses": {"still": {"S": ["casco.s"]}, "wave": {"S": ["casco.s"]}}}]}}}
)");
    RootFixture::Write(folder / "definitions" / "person.json", R"({"definitionId": "person", "familyId": "people", "slots": [
  {"slot": "torso", "required": true, "fallback": "body0", "accepts": ["body0"]},
  {"slot": "head", "required": true, "fallback": "head0", "accepts": ["head0"]}], "representations": {"2d": "person.v1"}}
)");
    OrderedJson manifest{{"schemaVersion", 1},
                         {"catalogId", "people"},
                         {"catalogVersion", "1.0.0"},
                         {"shared", false},
                         {"imports", OrderedJson::array()},
                         {"definitions", {"definitions/person.json"}},
                         {"parts", {"parts/body0.json", "parts/head0.json", "parts/bandana.json", "parts/casco.json"}},
                         {"rigs2d", {"rigs/person.v1.json"}},
                         {"clips2d", {"clips/still.json", "clips/wave.json"}},
                         {"pages", OrderedJson::array({OrderedJson{{"pageId", "base"}, {"texture", "People/1.0.0/base.png"}, {"width", 32}, {"height", 16},
                                                                   {"sha256", Sha256Hex(page)}}})},
                         {"migrations", OrderedJson::array()}};
    RootFixture::Write(folder / "catalog.json", manifest.dump(2) + "\n");
  }

  std::vector<AeProject::Descriptor> Games(const AeProject::Catalog &catalog, const fs::path &root) {
    std::vector<AeProject::Problem> problems;
    std::vector<AeProject::Descriptor> games;
    for (const AeProject::LoadedProject &project : AeProject::LoadProjects(catalog, root, {}, AeProject::ResolveMode::Plan, problems).projects) {
      games.push_back(project.descriptor);
    }
    for (const AeProject::Problem &problem : problems) {
      std::fprintf(stderr, "validate: %s\n", AeProject::Format(problem).c_str());
    }
    return games;
  }

  void Print(const std::vector<std::string> &problems, const char *where) {
    for (const std::string &problem : problems) {
      std::fprintf(stderr, "%s: %s\n", where, problem.c_str());
    }
  }

  std::vector<std::size_t> Range(std::size_t from, std::size_t to) {
    std::vector<std::size_t> indices;
    for (std::size_t i = from; i < to; ++i) {
      indices.push_back(i);
    }
    return indices;
  }

  // Cada celda ya etiquetada como «still» en S, otra vez como «wave»: la misma región, el mismo fragmento y su propio cuadro.
  bool AddWave(ImportSheet &sheet) {
    const std::size_t count = sheet.Cells().size();
    std::string problem;
    for (std::size_t i = 0; i < count; ++i) {
      const ImportCell cell = sheet.Cells()[i];
      if (!sheet.AddCell(cell.rect, problem) || (!cell.label.fragment.empty() && !sheet.SetFragment({count + i}, cell.label.fragment))) {
        std::fprintf(stderr, "wave: %s\n", problem.c_str());
        return false;
      }
    }
    return sheet.SetAction(Range(0, count), "still") && sheet.SetView(Range(0, count * 2), CharacterView::S) && sheet.SetAction(Range(count, count * 2), "wave") &&
           sheet.NumberUnframed() == count * 2;
  }

  // Los fragmentos de un actor quieto en S, por pieza y fragmento, en el orden en que se dibujan.
  std::vector<std::string> Drawn(const std::shared_ptr<const CharacterCatalog2D> &catalog, const CharacterAppearance *appearance = nullptr,
                                 std::vector<CharacterDrawFragment> *out = nullptr) {
    AnimationManager animations;
    CharacterSprite2D agent(catalog, PREVIEW_DEFINITION, animations, 1);
    agent.SetView(CharacterView::S);
    CharacterProblems problems;
    if (appearance != nullptr && !agent.ApplyAppearance(*appearance, problems)) {
      return {"appearance rejected"};
    }
    (void)agent.SetAction("still", &problems);
    std::vector<std::string> drawn;
    for (const CharacterDrawFragment &fragment : agent.Fragments()) {
      drawn.push_back(std::string(fragment.part) + "/" + std::string(fragment.fragment));
      if (out != nullptr) {
        out->push_back(fragment);
      }
    }
    return drawn;
  }

  std::optional<PublishPlan> PlanOf(Workbench &bench) {
    std::vector<std::string> problems;
    std::optional<PublishPlan> plan = bench.PlanSheetPublish(problems);
    Print(problems, "plan");
    return plan;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_characterlab_assembly");
  const fs::path root = workspace.Root() / "Taller";
  const fs::path content = root / "Content";
  const AeProject::Catalog generator = AeProject::LoadCatalog(RootFixture::CATALOG);
  EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", "Plaza", "--profile", "minimal@1", "--enable", "character-2d"}) == 0);
  WritePeopleCatalog(content);
  const fs::path descriptor = root / AeProject::Text::PathFromUtf8(AeProject::DescriptorPath("Plaza"));
  RootFixture::Write(descriptor, AeProject::SetCharacterCatalogInDescriptor(RootFixture::Read(descriptor), PEOPLE));

  Workbench bench;
  bench.Sync(root, Games(generator, root), 1);
  EXPECT_TRUE(bench.Select("Plaza") && bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "people@1.0.0");
  Print(bench.Catalog().problems, "catalog");
  if (!bench.Catalog().catalog) {
    return TestSupport::Result();
  }

  // 1. Pieza por capas (FAB-03): sin dibujo o con el lienzo vacío no hay pieza.
  std::string problem;
  EXPECT_FALSE(bench.SheetFromLayers(problem));
  EXPECT_TRUE(Contains(problem, "open a drawing first"));
  EXPECT_TRUE(bench.Create("Capas", 16, 24, problem) && bench.Document() != nullptr);
  if (bench.Document() == nullptr) {
    return TestSupport::Result();
  }
  problem.clear();
  EXPECT_FALSE(bench.SheetFromLayers(problem));
  EXPECT_TRUE(Contains(problem, "has no visible pixel"));

  // Las capas: crear, duplicar, reordenar, ocultar, una vacía, opacidad y bloqueo, como las haría el autor en el panel Capas.
  DrawingDocument &document = *bench.Document();
  const LayerId torso = document.Active();
  EXPECT_TRUE(document.RenameLayer(torso, "Torso") && PaintRect(document, 4, 12, 11, 23, ORANGE));
  EXPECT_TRUE(document.AddLayer("Brazo izquierdo") && PaintRect(document, 2, 13, 3, 20, GREEN));
  EXPECT_TRUE(document.DuplicateLayer(document.Active(), "Brazo derecho"));
  const LayerId right = document.Active();
  EXPECT_TRUE(document.AddLayer("1 manga") && PaintRect(document, 12, 13, 13, 15, BLUE));
  EXPECT_TRUE(document.MoveLayer(document.Active(), 0)); // la manga pasa al fondo
  EXPECT_TRUE(document.SelectLayer(right));
  EXPECT_TRUE(document.AddLayer("boceto") && PaintRect(document, 0, 0, 15, 23, GREY) && document.SetLayerVisible(document.Active(), false));
  EXPECT_TRUE(document.AddLayer("vacía"));
  EXPECT_TRUE(document.AddLayer("sombra") && PaintRect(document, 4, 22, 11, 23, BLACK) && document.SetLayerOpacity(document.Active(), 50));
  EXPECT_TRUE(document.AddLayer("TORSO") && PaintRect(document, 6, 16, 9, 17, RED));
  EXPECT_TRUE(document.AddLayer("Head") && PaintRect(document, 6, 4, 9, 11, SKIN));
  EXPECT_TRUE(document.SetLayerLocked(torso, true));
  const Bitmap composite = document.Composite();

  EXPECT_TRUE(bench.SheetFromLayers(problem) && bench.Sheet() != nullptr && bench.SheetName() == "Capas");
  EXPECT_FALSE(bench.Dirty()); // el dibujo se guardó antes de pasar a la mesa
  if (bench.Sheet() == nullptr) {
    return TestSupport::Result();
  }
  ImportSheet &sheet = *bench.Sheet();
  // Una celda por capa visible con arte, en el orden del dibujo: sin el boceto oculto ni la capa vacía.
  const std::vector<std::string> ids{"capa-1_manga", "torso", "brazo_izquierdo", "brazo_derecho", "sombra", "torso-2", "head"};
  EXPECT_TRUE(sheet.Cells().size() == ids.size() && sheet.Image().Width() == 16 * 7 && sheet.Image().Height() == 24 && sheet.Part().fragments.size() == ids.size());
  for (std::size_t i = 0; i < std::min(ids.size(), std::min(sheet.Cells().size(), sheet.Part().fragments.size())); ++i) {
    const ImportCell &cell = sheet.Cells()[i];
    const FragmentSpec &fragment = sheet.Part().fragments[i];
    EXPECT_TRUE(cell.rect == (CellRect{static_cast<int>(i) * 16, 0, 16, 24}) && cell.label.fragment == ids[i] && fragment.id == ids[i]);
    // La capa que se llama como una del rig va a ella; las demás, a la que propone la pieza. El socket es el propuesto.
    EXPECT_TRUE(fragment.layer == (ids[i] == "head" ? "head" : "torso") && fragment.socket == "hips");
  }
  // Cada celda es su capa sola, con su opacidad: la sombra al 50 % y nada del boceto oculto.
  EXPECT_TRUE(sheet.Image().At(1 * 16 + 4, 12) == ORANGE && sheet.Image().At(0 * 16 + 12, 13) == BLUE && sheet.Image().At(3 * 16 + 2, 13) == GREEN);
  const Rgba shadow = sheet.Image().At(4 * 16 + 4, 22);
  EXPECT_TRUE(shadow.a > 100 && shadow.a < 160 && shadow.r == 0);
  bool grey = false;
  for (int y = 0; y < sheet.Image().Height(); ++y) {
    for (int x = 0; x < sheet.Image().Width(); ++x) {
      grey = grey || sheet.Image().At(x, y) == GREY;
    }
  }
  EXPECT_FALSE(grey);

  // Etiquetada «still» y «wave» en S, valida sola; la vista ensamblada lleva la última cabeza del rig, bandana, que no dibuja «wave»:
  // no vale, pero no impide validar ni publicar la pieza.
  EXPECT_TRUE(AddWave(sheet) && bench.CheckSheet());
  Print(bench.Check().problems, "check capas");
  const std::vector<CandidateSlot> withBandana{{"torso", "capas"}, {"head", "bandana"}};
  EXPECT_TRUE(AssemblySlots(*bench.Catalog().catalog, sheet.Part()) == withBandana);
  EXPECT_TRUE(bench.Check().catalog && !bench.Check().assembled && Contains(bench.Check().assemblyProblem, "wave") &&
              Contains(bench.Check().assemblyProblem, "bandana"));
  // El compositor dibuja los fragmentos de una misma capa del rig en el orden del dibujo, y la cabeza encima.
  std::vector<std::string> order;
  for (const std::string &id : ids) {
    order.push_back("capas/" + id);
  }
  EXPECT_TRUE(bench.Check().catalog && Drawn(bench.Check().catalog) == order);

  // Publicada, el orden queda en los metadatos de sus fragmentos.
  std::optional<PublishPlan> plan = PlanOf(bench);
  EXPECT_TRUE(plan && plan->to.catalogVersion == "1.1.0");
  if (!plan || !bench.PublishSheet(generator, *plan).ok) {
    EXPECT_TRUE(false);
    return TestSupport::Result();
  }
  CharacterProblems loaded;
  const std::shared_ptr<const CharacterCatalog2D> v110 = CharacterCatalog2D::Load(content, {"people", "1.1.0", plan->to.manifest}, loaded);
  std::vector<std::string> published;
  if (const CharacterPart2D *art = v110 ? v110->FindArt("capas") : nullptr) {
    for (const CharacterFragment2D &fragment : art->fragments) {
      published.push_back(fragment.id);
    }
  }
  EXPECT_TRUE(published == ids);
  const std::string partFile = RootFixture::Read(content / "Characters/People/1.1.0/parts/capas.json");
  EXPECT_FALSE(partFile.empty());

  // Una paleta, para reabrirla con lo demás.
  Palette palette;
  palette.name = "Piel";
  palette.colors = {SKIN, ORANGE, Rgba{120, 70, 40, 255}};
  EXPECT_TRUE(bench.StorePalette(palette, problem));
  const std::vector<ImportCell> cells = sheet.Cells();
  const PartSpec part = sheet.Part();
  EXPECT_TRUE(bench.Close(problem) && bench.CloseImport(problem));

  // 2. Otra sesión de autoría (FAB-04): el dibujo con sus capas, la hoja con sus celdas y su pieza, la paleta y la versión publicada.
  Workbench again;
  again.Sync(root, Games(generator, root), 1);
  EXPECT_TRUE(again.Select("Plaza") && again.Catalog().catalog && again.Catalog().catalog->Identity() == "people@1.1.0");
  EXPECT_TRUE(again.Open("Capas", problem) && again.Document() != nullptr);
  if (const DrawingDocument *reopened = again.Document()) {
    std::vector<std::string> names;
    for (const Layer &layer : reopened->Layers().Layers()) {
      names.push_back(layer.name);
    }
    const std::vector<std::string> expected{"1 manga", "Torso", "Brazo izquierdo", "Brazo derecho", "boceto", "vacía", "sombra", "TORSO", "Head"};
    EXPECT_TRUE(names == expected && reopened->Composite() == composite);
    const std::vector<Layer> &layers = reopened->Layers().Layers();
    EXPECT_TRUE(layers.size() == 9 && layers[1].locked && !layers[4].visible && layers[6].opacity == 50);
  }
  EXPECT_TRUE(again.OpenImport("Capas", problem) && again.Sheet() != nullptr && again.Sheet()->Cells() == cells && again.Sheet()->Part() == part);
  EXPECT_TRUE(std::ranges::any_of(again.Palettes(), [&](const Palette &stored) { return stored.name == "Piel" && stored.colors == palette.colors; }));
  EXPECT_TRUE(RootFixture::Read(content / "Characters/People/1.1.0/parts/capas.json") == partFile);
  EXPECT_TRUE(again.CloseImport(problem) && again.Close(problem));

  // 3. Vista ensamblada (FAB-02): una cabeza desde el lienzo, con una variante y un canal tintable, se ve con el torso publicado.
  EXPECT_TRUE(again.Create("Cabeza", 16, 24, problem) && again.Document() != nullptr);
  if (again.Document() == nullptr) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(PaintRect(*again.Document(), 5, 6, 10, 12, SKIN) && again.SheetFromDrawing(problem) && again.Sheet() != nullptr);
  if (again.Sheet() == nullptr) {
    return TestSupport::Result();
  }
  ImportSheet &head = *again.Sheet();
  PartSpec spec;
  spec.id = "cabeza";
  spec.slot = "head";
  spec.family = "people";
  spec.rig = "person.v1";
  spec.variants = {"standard", "palida"};
  spec.channels = {"piel"};
  spec.fragments.push_back({"cabeza", "head", "neck", "piel"});
  EXPECT_TRUE(head.SetPart(spec) && AddWave(head) && again.CheckSheet());
  Print(again.Check().problems, "check cabeza");
  if (!again.Check().assemblyProblem.empty()) {
    Print({again.Check().assemblyProblem}, "assembly cabeza");
  }
  // El torso del slot es la última pieza del rig que lo ocupa: la que se acaba de publicar.
  const std::vector<CandidateSlot> withTorso{{"torso", "capas"}, {"head", "cabeza"}};
  const CandidateCheck &check = again.Check();
  EXPECT_TRUE(check.catalog && check.assembled && check.slots == withTorso && check.assemblyProblem.empty());
  if (!check.assembled) {
    return TestSupport::Result();
  }
  // Las dos piezas en el compositor: el torso detrás, con sus fragmentos en su orden, y la cabeza delante.
  std::vector<std::string> together;
  for (const std::string &id : ids) {
    if (id != "head") {
      together.push_back("capas/" + id);
    }
  }
  together.push_back("capas/head");
  together.push_back("cabeza/cabeza");
  std::vector<CharacterDrawFragment> fragments;
  EXPECT_TRUE(Drawn(check.assembled, nullptr, &fragments) == together);
  // La página del torso está en la copia del candidato: la vista previa la carga de ahí; la de la cabeza es la hoja.
  for (const CharacterDrawFragment &fragment : fragments) {
    const bool own = fragment.part == "cabeza";
    EXPECT_TRUE(own == (fragment.page == check.assembledPage));
    EXPECT_TRUE(fragment.page < check.assembled->Pages().size() &&
                fs::exists(check.assembledContent / "Textures" / AeProject::Text::PathFromUtf8(check.assembled->Pages()[fragment.page].texture)));
  }
  // Variante y color de canal solo en el slot de la pieza, como en la vista previa: el torso no tiene «palida» ni «piel».
  AnimationManager animations;
  CharacterSprite2D probe(check.assembled, PREVIEW_DEFINITION, animations, 1);
  CharacterAppearance appearance = probe.Appearance();
  EXPECT_TRUE(appearance.slots.contains("head") && appearance.slots.contains("torso"));
  appearance.slots["head"].variant = "palida";
  appearance.slots["head"].colors["piel"] = CharacterColor{255, 0, 0, 255};
  fragments.clear();
  EXPECT_TRUE(Drawn(check.assembled, &appearance, &fragments) == together);
  for (const CharacterDrawFragment &fragment : fragments) {
    EXPECT_TRUE(fragment.color == (fragment.part == "cabeza" ? CharacterColor{255, 0, 0, 255} : CharacterColor{}));
  }
  CharacterAppearance everywhere = probe.Appearance();
  everywhere.slots["torso"].variant = "palida";
  EXPECT_TRUE(Drawn(check.assembled, &everywhere) == std::vector<std::string>{"appearance rejected"});

  // 4. La pieza nace con el slot, la capa y el socket que propone el rig (04 §9.1): un dibujo que se llama como un slot de la definición
  // va a ese slot, a la capa del mismo nombre y al socket de la pieza de reserva del slot; con otro nombre, a los primeros.
  EXPECT_TRUE(again.Create("Head", 16, 24, problem) && again.Document() != nullptr);
  if (again.Document() != nullptr) {
    EXPECT_TRUE(PaintRect(*again.Document(), 5, 6, 10, 12, SKIN) && again.SheetFromDrawing(problem) && again.Sheet() != nullptr);
  }
  if (again.Sheet() != nullptr) {
    const PartSpec &proposed = again.Sheet()->Part();
    EXPECT_TRUE(proposed.id == "head" && proposed.slot == "head" && proposed.rig == "person.v1" && proposed.family == "people");
    EXPECT_TRUE(proposed.fragments.size() == 1 && proposed.fragments[0].id == "head" && proposed.fragments[0].layer == "head" &&
                proposed.fragments[0].socket == "neck");
  }
  EXPECT_TRUE(again.Create("Gorro", 16, 24, problem) && again.Document() != nullptr);
  if (again.Document() != nullptr) {
    EXPECT_TRUE(PaintRect(*again.Document(), 5, 6, 10, 12, SKIN) && again.SheetFromDrawing(problem) && again.Sheet() != nullptr);
  }
  if (again.Sheet() != nullptr) {
    const PartSpec &proposed = again.Sheet()->Part();
    EXPECT_TRUE(proposed.slot == "torso" && proposed.fragments.size() == 1 && proposed.fragments[0].layer == "torso" && proposed.fragments[0].socket == "hips");
  }
  return TestSupport::Result();
}
