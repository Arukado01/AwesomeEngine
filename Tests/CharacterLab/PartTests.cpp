// Ficha de pieza (5C.3, 04 §10): identidad, cobertura y dependencias; editar metadatos o arte con el mismo partId, PATCH o MINOR.
#include "CharacterLab/Appearance.h"
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/PartCard.h"
#include "CharacterLab/Publish.h"
#include "CharacterLab/SavedAppearance.h"
#include "CharacterLab/Workbench.h"
#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Templates.h"
#include "RootFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"
#include "Utils/Sha256.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using namespace AeCharacterLab;
  using OrderedJson = nlohmann::ordered_json;

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES; // Tests/Fixtures/Characters: A, B y Common, cada uno con la forma de Content/
  const AeProject::CharacterCatalogRef FIXTURE_A{"fixture-a", "1.0.0", "Characters/FixtureA/1.0.0/catalog.json"};
  const AeProject::CharacterCatalogRef TILES{"tiles", "1.0.0", "Characters/Tiles/1.0.0/catalog.json"};
  constexpr Rgba STONE{120, 120, 130, 255};
  constexpr Rgba ORANGE{200, 120, 0, 255};

  bool Contains(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

  bool AnyContains(const std::vector<std::string> &lines, const std::string &part) {
    return std::ranges::any_of(lines, [&](const std::string &line) { return Contains(line, part); });
  }

  void Print(const std::vector<std::string> &problems, const char *where) {
    for (const std::string &problem : problems) {
      std::fprintf(stderr, "%s: %s\n", where, problem.c_str());
    }
  }

  void Fill(Bitmap &image, int x0, int y0, int x1, int y1, Rgba color) {
    for (int y = y0; y <= y1; ++y) {
      for (int x = x0; x <= x1; ++x) {
        image.Set(x, y, color);
      }
    }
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

  // El catálogo de Plaza: el de las pruebas de publicar, un rig de una vista con un clip de dos cuadros y la piedra en su definición.
  void WriteTilesCatalog(const fs::path &content) {
    const fs::path folder = content / "Characters" / "Tiles" / "1.0.0";
    Bitmap stones(16, 16);
    Fill(stones, 2, 2, 13, 15, STONE);
    const std::string page = PngBytes(stones).value_or("");
    RootFixture::Write(content / "Textures" / "Tiles" / "1.0.0" / "stones.png", page);
    RootFixture::Write(folder / "rigs" / "tile.v1.json",
                       R"({"rigId": "tile.v1", "revision": 1, "projection": "topdown", "scale": 1, "canvas": [16, 16], "root": [8, 15], "directions": 4,
  "hysteresis": 0, "sockets": [{"socketId": "base"}], "layers": ["tile"], "order": {"S": ["tile"]}, "actions": {"still": "still"},
  "poses": {"still": {"S": [{"base": [8, 15]}, {"base": [8, 15]}]}},
  "fallbacks": [{"view": "N", "from": "S", "operation": "use"}, {"view": "E", "from": "S", "operation": "use"}, {"view": "W", "from": "S", "operation": "use"}]}
)");
    RootFixture::Write(folder / "clips" / "still.json", R"({"clipId": "still", "frames": 2, "fps": 2, "mode": "loop", "mirror": false, "entryMarks": [], "marks": []}
)");
    RootFixture::Write(folder / "parts" / "stone.json", R"({"partId": "stone", "slot": "body", "families": ["tiles"], "variants": ["standard"], "channels": [],
  "visibilityEditable": false, "representations": {"2d": {"mirror": false, "hides": [],
  "regions": {"stone.s": {"page": "stones", "rect": [2, 2, 12, 14], "pivot": [6, 13]}},
  "fragments": [{"fragmentId": "stone", "layer": "tile", "socket": "base", "poses": {"still": {"S": ["stone.s", "stone.s"]}}}]}}}
)");
    RootFixture::Write(folder / "definitions" / "tile.json",
                       R"({"definitionId": "tile", "familyId": "tiles", "slots": [{"slot": "body", "required": true, "fallback": "stone", "accepts": ["stone"]}],
  "representations": {"2d": "tile.v1"}}
)");
    OrderedJson manifest{{"schemaVersion", 1},
                         {"catalogId", "tiles"},
                         {"catalogVersion", "1.0.0"},
                         {"shared", false},
                         {"imports", OrderedJson::array()},
                         {"definitions", {"definitions/tile.json"}},
                         {"parts", {"parts/stone.json"}},
                         {"rigs2d", {"rigs/tile.v1.json"}},
                         {"clips2d", {"clips/still.json"}},
                         {"pages", OrderedJson::array({OrderedJson{{"pageId", "stones"}, {"texture", "Tiles/1.0.0/stones.png"}, {"width", 16}, {"height", 16},
                                                                   {"sha256", Sha256Hex(page)}}})},
                         {"migrations", OrderedJson::array()}};
    RootFixture::Write(folder / "catalog.json", manifest.dump(2) + "\n");
  }

  std::optional<PublishPlan> EditPlan(Workbench &bench, const std::string &part, const PartChange &change, std::vector<std::string> &problems) {
    problems.clear();
    std::optional<PublishPlan> plan = bench.PlanPartEdit(part, change, problems);
    return plan;
  }

  const FragmentPose *PoseOf(const FragmentCard &fragment, const std::string &action, CharacterView view) {
    const auto found = std::ranges::find_if(fragment.poses, [&](const FragmentPose &pose) { return pose.action == action && pose.view == view; });
    return found != fragment.poses.end() ? &*found : nullptr;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  // Una raíz con dos juegos: Feria, con fixture-a@1.0.0 y Common, y Plaza, con el catálogo de baldosas.
  const TestSupport::TempWorkspace workspace("ae_characterlab_parts");
  const fs::path root = workspace.Root() / "Taller";
  const fs::path content = root / "Content";
  const AeProject::Catalog generator = AeProject::LoadCatalog(RootFixture::CATALOG);
  for (const char *game : {"Feria", "Plaza"}) {
    EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", game, "--profile", "minimal@1", "--enable", "character-2d"}) == 0);
  }
  for (const char *part : {"A", "Common"}) {
    fs::copy(FIXTURES / part, content, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
  }
  WriteTilesCatalog(content);
  const fs::path feria = root / AeProject::Text::PathFromUtf8(AeProject::DescriptorPath("Feria"));
  const fs::path plaza = root / AeProject::Text::PathFromUtf8(AeProject::DescriptorPath("Plaza"));
  RootFixture::Write(feria, AeProject::SetCharacterCatalogInDescriptor(RootFixture::Read(feria), FIXTURE_A));
  RootFixture::Write(plaza, AeProject::SetCharacterCatalogInDescriptor(RootFixture::Read(plaza), TILES));

  Workbench bench;
  bench.Sync(root, Games(generator, root), 1);
  EXPECT_TRUE(bench.Select("Feria") && bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "fixture-a@1.0.0");
  const std::shared_ptr<const CharacterCatalog2D> fixture = bench.Catalog().catalog;
  if (!fixture) {
    return TestSupport::Result();
  }

  // 1. La ficha (04 §10.2): identidad, rigs para los que está dibujada, fragmentos con sus cuadros y pivotes, y quién la usa.
  std::optional<PartCard> card = CardOf(root, "Feria", *fixture, "linen01");
  EXPECT_TRUE(card.has_value());
  if (!card) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(card->slot == "torso" && card->families == (std::vector<std::string>{"human.small"}) && card->channels == (std::vector<std::string>{"cloth"}));
  EXPECT_TRUE(card->visibilityEditable && card->mirror && card->local && card->rigs == (std::vector<std::string>{"small.v1", "small8.v1"}));
  EXPECT_TRUE(card->fragments.size() == 1 && card->fragments[0].layer == "torso" && card->fragments[0].socket == "body" && card->fragments[0].channel == "cloth");
  const FragmentPose *walkSouth = card->fragments.empty() ? nullptr : PoseOf(card->fragments[0], "walk", CharacterView::S);
  EXPECT_TRUE(walkSouth != nullptr && walkSouth->frames == 8 && walkSouth->pivot == (CharacterPoint{8, 18}) && !walkSouth->varies);
  EXPECT_TRUE(card->accepted == (std::vector<std::pair<std::string, std::string>>{{"settler", "torso"}, {"scout", "torso"}}) && card->appearances.empty());
  CharacterProblems problems;
  const std::optional<AppearanceDraft> start = AppearanceDraft::Start(fixture, "settler", problems);
  EXPECT_TRUE(start && bench.SaveAppearance("heroe", start->Applied(), false).empty());
  card = CardOf(root, "Feria", *fixture, "linen01");
  EXPECT_TRUE(card && card->appearances == (std::vector<std::string>{"heroe"}));
  EXPECT_TRUE(CardOf(root, "Feria", *fixture, "common:hat01") && !CardOf(root, "Feria", *fixture, "common:hat01")->local);
  EXPECT_FALSE(CardOf(root, "Feria", *fixture, "nadie").has_value());
  // Su cobertura sola en small.v1: S, E y N con dibujo propio y W con el espejo de E.
  const CharacterRig2D *small = fixture->FindRig("small.v1");
  const std::vector<CoverageRow> rows = small != nullptr ? PartCoverage(*fixture, *small, "linen01", "standard") : std::vector<CoverageRow>{};
  const auto walk = std::ranges::find_if(rows, [](const CoverageRow &row) { return row.action == "walk"; });
  EXPECT_TRUE(walk != rows.end() && walk->cells.size() == 4);
  if (walk != rows.end()) {
    for (const CoverageCell &cell : walk->cells) {
      const bool expected = cell.view == CharacterView::W ? cell.source && cell.source->mirror && cell.source->from == CharacterView::E : cell.source && cell.source->Authored();
      EXPECT_TRUE(expected);
    }
  }

  // 2. Metadatos con el mismo partId: añadir variante, canal u ocultar es MINOR; otro canal en un fragmento es PATCH; quitar o importadas, no.
  std::vector<std::string> planProblems;
  PartChange worn;
  worn.variants = {"worn"};
  std::optional<PublishPlan> minor = EditPlan(bench, "linen01", worn, planProblems);
  Print(planProblems, "worn");
  EXPECT_TRUE(minor && minor->edit && !minor->patch && minor->to.catalogVersion == "1.1.0" && minor->part == "linen01" && minor->page.empty());
  if (minor) {
    EXPECT_TRUE(minor->created == (std::vector<std::string>{"Characters/FixtureA/1.1.0/catalog.json", "Characters/FixtureA/1.1.0/parts/linen01.json",
                                                            "Characters/FixtureA/1.1.0/migrations/1.0.0-1.1.0.json"}));
    EXPECT_TRUE(std::ranges::find(minor->copied, "Characters/FixtureA/1.1.0/parts/linen01.json") == minor->copied.end());
    const OrderedJson record = OrderedJson::parse(minor->partBytes);
    EXPECT_TRUE(record["variants"] == OrderedJson::array({"standard", "worn"}) && record["partId"] == "linen01");
  }
  PartChange plain;
  plain.fragmentChannels = {{"body", ""}};
  const std::optional<PublishPlan> patch = EditPlan(bench, "linen01", plain, planProblems);
  Print(planProblems, "plain");
  // 1.0.1 ya está en Content/ con otro contenido (el fixture): se salta y nace 1.0.2.
  EXPECT_TRUE(patch && patch->patch && patch->to.catalogVersion == "1.0.2" && patch->skipped == (std::vector<std::string>{"1.0.1"}));
  PartChange trim;
  trim.channels = {"trim"};
  trim.fragmentChannels = {{"body", "trim"}};
  EXPECT_TRUE(EditPlan(bench, "linen01", trim, planProblems) && !EditPlan(bench, "linen01", trim, planProblems)->patch);
  PartChange hideable;
  hideable.visibilityEditable = true;
  EXPECT_TRUE(EditPlan(bench, "face01", hideable, planProblems) && !EditPlan(bench, "face01", hideable, planProblems)->patch);
  PartChange locked;
  locked.visibilityEditable = false;
  EXPECT_TRUE(!EditPlan(bench, "linen01", locked, planProblems) && AnyContains(planProblems, "can be hidden"));
  EXPECT_TRUE(!EditPlan(bench, "common:hat01", worn, planProblems) && AnyContains(planProblems, "imported"));
  EXPECT_TRUE(!EditPlan(bench, "linen01", PartChange{}, planProblems) && AnyContains(planProblems, "nothing changes"));
  PartChange badVariant;
  badVariant.variants = {"Muy Gastada"};
  EXPECT_TRUE(!EditPlan(bench, "linen01", badVariant, planProblems) && AnyContains(planProblems, "not a valid"));
  PartChange again;
  again.variants = {"standard"};
  EXPECT_TRUE(!EditPlan(bench, "linen01", again, planProblems) && AnyContains(planProblems, "already has"));
  PartChange ghost;
  ghost.fragmentChannels = {{"nope", "cloth"}};
  EXPECT_TRUE(!EditPlan(bench, "linen01", ghost, planProblems) && AnyContains(planProblems, "no fragment 'nope'"));
  PartChange undeclared;
  undeclared.fragmentChannels = {{"body", "gold"}};
  EXPECT_TRUE(!EditPlan(bench, "linen01", undeclared, planProblems) && AnyContains(planProblems, "'gold'"));

  // Publicar la MINOR: la versión nueva lleva la variante; la anterior queda intacta y la apariencia guardada migra.
  const std::string oldRecord = RootFixture::Read(content / "Characters" / "FixtureA" / "1.0.0" / "parts" / "linen01.json");
  EXPECT_TRUE(minor && bench.PublishPartEdit(generator, *minor).ok);
  bench.Sync(root, Games(generator, root), 2);
  const std::shared_ptr<const CharacterCatalog2D> widened = bench.Catalog().catalog;
  EXPECT_TRUE(widened && widened->Identity() == "fixture-a@1.1.0" && widened->Model().FindPart("linen01")->variants == (std::vector<std::string>{"standard", "worn"}));
  EXPECT_TRUE(RootFixture::Read(content / "Characters" / "FixtureA" / "1.0.0" / "parts" / "linen01.json") == oldRecord);
  const SavedAppearance heroe = bench.OpenAppearance("heroe");
  EXPECT_TRUE(heroe.appearance && bench.ProposeMigration(*heroe.appearance, problems).has_value());

  // 3. El arte vuelve a la mesa (04 §9.1): la página de la pieza y una celda por cuadro, con su pivote y su etiqueta.
  std::string problem;
  EXPECT_TRUE(!SheetOfPart(content, *widened, "common:hat01", problem) && Contains(problem, "imported"));
  const std::optional<PartSheet> fromFixture = SheetOfPart(content, *widened, "linen01", problem);
  EXPECT_TRUE(fromFixture && fromFixture->cells.size() == 85 && fromFixture->part.rig == "small.v1" && fromFixture->part.slot == "torso");
  if (fromFixture) {
    EXPECT_TRUE(fromFixture->part.fragments.size() == 1 && fromFixture->part.fragments[0].channel == "cloth" && fromFixture->cells[0].pivot == (Point{8, 18}));
  }

  // 4. En Plaza: una pieza publicada desde la mesa vuelve a ella, idéntica; sin cambios no hay nada que publicar, y un pivote nuevo es PATCH.
  EXPECT_TRUE(bench.Select("Plaza") && bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "tiles@1.0.0");
  Bitmap tiles(32, 16);
  Fill(tiles, 4, 6, 11, 15, ORANGE);
  Fill(tiles, 20, 6, 27, 15, ORANGE);
  const fs::path png = workspace.Root() / "fuera" / "Fichas.png";
  EXPECT_TRUE(WritePng(png, tiles).empty());
  EXPECT_TRUE(bench.CreateImport(png, problem) && bench.Sheet() != nullptr);
  if (bench.Sheet() == nullptr) {
    return TestSupport::Result();
  }
  PartSpec spec;
  spec.id = "ficha";
  spec.slot = "body";
  spec.family = "tiles";
  spec.rig = "tile.v1";
  spec.fragments.push_back({"tile", "tile", "base", ""});
  ImportSheet &first = *bench.Sheet();
  EXPECT_TRUE(first.CutGrid(GridSpec{0, 0, 16, 16, 0, 0, 2, 1}, problem) && first.SetPart(spec) && first.SetAction({0, 1}, "still") &&
              first.SetView({0, 1}, CharacterView::S) && first.Number({0, 1}, 0) && bench.CheckSheet());
  planProblems.clear();
  std::optional<PublishPlan> added = bench.PlanSheetPublish(planProblems);
  Print(planProblems, "ficha");
  EXPECT_TRUE(added && !added->edit && bench.PublishSheet(generator, *added).ok);
  bench.Sync(root, Games(generator, root), 3);
  EXPECT_TRUE(bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "tiles@1.1.0");
  EXPECT_TRUE(bench.SheetFromPart("ficha", problem) && bench.Sheet() != nullptr && bench.SheetName() == "ficha");
  Print({problem}, "sheet from part");
  if (bench.Sheet() == nullptr || bench.SheetName() != "ficha") {
    return TestSupport::Result();
  }
  ImportSheet &again2 = *bench.Sheet();
  EXPECT_TRUE(again2.Cells().size() == 2 && !again2.Trim() && again2.Part().id == "ficha" && again2.Part().rig == "tile.v1" && again2.Part().family == "tiles");
  EXPECT_TRUE(again2.Cells()[0].pivot == (Point{4, 9}) && again2.Cells()[1].label.frame == 1 && again2.Cells()[1].label.view == CharacterView::S);
  // La mesa la valida sustituyendo la publicada en el candidato; publicarla tal cual no cambia nada.
  EXPECT_TRUE(bench.CheckSheet());
  Print(bench.Check().problems, "check");
  planProblems.clear();
  EXPECT_TRUE(!bench.PlanSheetPublish(planProblems) && AnyContains(planProblems, "nothing changes"));
  EXPECT_TRUE(again2.SetPivot({0, 1}, Point{4, 8}) && bench.CheckSheet());
  planProblems.clear();
  std::optional<PublishPlan> moved = bench.PlanSheetPublish(planProblems);
  Print(planProblems, "pivote");
  EXPECT_TRUE(moved && moved->edit && moved->patch && moved->to.catalogVersion == "1.1.1" && moved->page == "ficha");
  if (moved) {
    EXPECT_TRUE(std::ranges::find(moved->created, "Textures/Tiles/1.1.1/ficha.png") != moved->created.end() &&
                std::ranges::find(moved->copied, "Textures/Tiles/1.1.1/ficha.png") == moved->copied.end() &&
                std::ranges::find(moved->copied, "Textures/Tiles/1.1.1/stones.png") != moved->copied.end());
    const OrderedJson record = OrderedJson::parse(moved->partBytes);
    EXPECT_TRUE(record["representations"]["2d"]["regions"]["tile.still.s.0"]["pivot"] == OrderedJson::array({4, 8}));
  }
  const std::string before = RootFixture::Read(content / "Characters" / "Tiles" / "1.1.0" / "parts" / "ficha.json");
  EXPECT_TRUE(moved && bench.PublishSheet(generator, *moved).ok);
  bench.Sync(root, Games(generator, root), 4);
  EXPECT_TRUE(bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "tiles@1.1.1");
  EXPECT_TRUE(RootFixture::Read(content / "Characters" / "Tiles" / "1.1.0" / "parts" / "ficha.json") == before); // la anterior, intacta
  if (bench.Catalog().catalog) {
    const std::optional<PartCard> edited = CardOf(root, "Plaza", *bench.Catalog().catalog, "ficha");
    const FragmentPose *still = edited && !edited->fragments.empty() ? PoseOf(edited->fragments[0], "still", CharacterView::S) : nullptr;
    EXPECT_TRUE(still != nullptr && still->pivot == (CharacterPoint{4, 8}));
  }
  // El contrato no cambia por la mesa: ni otro slot ni quitar una variante publicada.
  if (bench.Sheet() != nullptr) {
    PartSpec moved2 = bench.Sheet()->Part();
    moved2.slot = "cape";
    EXPECT_TRUE(bench.Sheet()->SetPart(moved2));
    bench.CheckSheet();
    planProblems.clear();
    EXPECT_TRUE(!bench.PlanSheetPublish(planProblems));
    moved2.slot = "body";
    moved2.variants = {"musgo"};
    EXPECT_TRUE(bench.Sheet()->SetPart(moved2) && bench.CheckSheet());
    planProblems.clear();
    EXPECT_TRUE(!bench.PlanSheetPublish(planProblems) && AnyContains(planProblems, "'standard'"));
  }
  return TestSupport::Result();
}
