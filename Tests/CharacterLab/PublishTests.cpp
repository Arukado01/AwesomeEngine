// Publicar piezas (5B.4, 04 §6.3 y §9.1): una versión nueva e inmutable del catálogo, validada por el Character System, y el descriptor
// del juego cambiado con el protocolo de escritores de 05 §6, con sus conflictos. También la pieza que nace de un dibujo del lienzo.
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/ImportFile.h"
#include "CharacterLab/Publish.h"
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
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using namespace AeCharacterLab;
  using OrderedJson = nlohmann::ordered_json;
  using namespace std::chrono_literals;

  // Un archivo abierto ya al volver, como lo abre el antivirus para analizarlo, que se cierra solo pasado ese tiempo (H-58).
  std::thread HoldFor(const fs::path &file, std::chrono::milliseconds time) {
    auto stream = std::make_shared<std::ifstream>(file, std::ios::binary);
    return std::thread([stream, time] {
      std::this_thread::sleep_for(time);
      stream->close();
    });
  }

  constexpr Rgba STONE{120, 120, 130, 255};
  constexpr Rgba ORANGE{200, 120, 0, 255};
  constexpr Rgba GREEN{40, 160, 60, 255};
  const AeProject::CharacterCatalogRef TILES{"tiles", "1.0.0", "Characters/Tiles/1.0.0/catalog.json"};

  bool Contains(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

  void Fill(Bitmap &image, int x0, int y0, int x1, int y1, Rgba color) {
    for (int y = y0; y <= y1; ++y) {
      for (int x = x0; x <= x1; ++x) {
        image.Set(x, y, color);
      }
    }
  }

  // El catálogo del juego: un rig de una vista dibujada (S, con alternativas) y un clip de dos cuadros, una pieza con su página y una
  // definición que la usa. Lo que importa es que la versión nueva lo copie entero y lleve sus páginas a su propia carpeta.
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

  // El descriptor sin characterCatalog: lo demás no puede cambiar al publicar.
  OrderedJson WithoutCatalog(const std::string &bytes) {
    OrderedJson json = OrderedJson::parse(bytes, nullptr, false);
    if (json.is_object()) {
      json.erase("characterCatalog");
    }
    return json;
  }

  void Print(const std::vector<std::string> &problems, const char *where) {
    for (const std::string &problem : problems) {
      std::fprintf(stderr, "%s: %s\n", where, problem.c_str());
    }
  }

  // Una hoja de dos celdas de 16 x 16 preparadas como los dos cuadros de «still» en S, y validada con la definición de vista previa.
  bool PrepareSheet(Workbench &bench, const fs::path &png, const std::string &part) {
    std::string problem;
    if (!bench.CreateImport(png, problem) || bench.Sheet() == nullptr) {
      std::fprintf(stderr, "import: %s\n", problem.c_str());
      return false;
    }
    ImportSheet &sheet = *bench.Sheet();
    PartSpec spec;
    spec.id = part;
    spec.slot = "body";
    spec.family = "tiles";
    spec.rig = "tile.v1";
    spec.fragments.push_back({"tile", "tile", "base", ""});
    // El pivote de la hoja entera, (16, 15), cae fuera de una celda de 16: cortar lo deja abajo en el centro de la celda, en los pies.
    const bool cut = sheet.CutGrid(GridSpec{0, 0, 16, 16, 0, 0, 2, 1}, problem) && sheet.DefaultPivot() == (Point{8, 15}) && sheet.SetPart(spec);
    const bool labeled = sheet.SetAction({0, 1}, "still") && sheet.SetView({0, 1}, CharacterView::S) && sheet.Number({0, 1}, 0);
    const bool valid = cut && labeled && bench.CheckSheet();
    if (!valid) {
      std::fprintf(stderr, "sheet %s: %s\n", part.c_str(), problem.c_str());
      Print(bench.Check().problems, "check");
    }
    return valid;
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
  const TestSupport::TempWorkspace workspace("ae_characterlab_publish");
  const fs::path root = workspace.Root() / "Taller";
  const fs::path content = root / "Content";
  const AeProject::Catalog generator = AeProject::LoadCatalog(RootFixture::CATALOG);
  EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", "Plaza", "--profile", "minimal@1", "--enable", "character-2d"}) == 0);
  WriteTilesCatalog(content);
  const fs::path descriptor = root / AeProject::Text::PathFromUtf8(AeProject::DescriptorPath("Plaza"));
  RootFixture::Write(descriptor, AeProject::SetCharacterCatalogInDescriptor(RootFixture::Read(descriptor), TILES));
  // La hoja: dos celdas con el mismo bloque naranja apoyado abajo; en el atlas compartirán su dibujo.
  Bitmap tiles(32, 16);
  Fill(tiles, 4, 6, 11, 15, ORANGE);
  Fill(tiles, 20, 6, 27, 15, ORANGE);
  const fs::path png = workspace.Root() / "fuera" / "Fichas.png";
  EXPECT_TRUE(WritePng(png, tiles).empty());

  Workbench bench;
  bench.Sync(root, Games(generator, root), 1);
  EXPECT_TRUE(bench.Select("Plaza") && bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "tiles@1.0.0");
  std::vector<std::string> problems;
  EXPECT_FALSE(bench.PlanSheetPublish(problems)); // sin hoja no hay nada que publicar
  EXPECT_TRUE(PrepareSheet(bench, png, "ficha"));

  // 1. El plan: la versión siguiente, un atlas con un solo dibujo para las dos regiones y los mismos bytes cada vez.
  EXPECT_TRUE(NextVersion("1.0.0") == "1.1.0" && NextVersion("2.9.3") == "2.10.0" && NextVersion("1.0.0", 3) == "1.3.0" && NextVersion("1.0").empty());
  std::optional<PublishPlan> plan = PlanOf(bench);
  EXPECT_TRUE(plan.has_value());
  if (!plan) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(plan->project == "Plaza" && plan->descriptorSha256 == Sha256Hex(RootFixture::Read(descriptor)) && plan->skipped.empty() && !plan->resumed);
  EXPECT_TRUE(plan->to.catalogVersion == "1.1.0" && plan->to.manifest == "Characters/Tiles/1.1.0/catalog.json" && plan->part == "ficha" && plan->page == "ficha");
  // Un bloque de 8 x 10: el ancho es la potencia de dos que alcanza la raíz del área con su separación (99 píxeles dan 10, y 10 da 16).
  EXPECT_TRUE(plan->regions == 2 && plan->blocks == 1 && plan->width == 16 && plan->height == 10 && plan->texture == "Tiles/1.1.0/ficha.png");
  EXPECT_TRUE(plan->created == (std::vector<std::string>{"Characters/Tiles/1.1.0/catalog.json", "Characters/Tiles/1.1.0/parts/ficha.json",
                                                         "Characters/Tiles/1.1.0/migrations/1.0.0-1.1.0.json", "Textures/Tiles/1.1.0/ficha.png"}));
  EXPECT_TRUE(plan->copied == (std::vector<std::string>{"Characters/Tiles/1.1.0/clips/still.json", "Characters/Tiles/1.1.0/definitions/tile.json",
                                                        "Characters/Tiles/1.1.0/parts/stone.json", "Characters/Tiles/1.1.0/rigs/tile.v1.json",
                                                        "Textures/Tiles/1.1.0/stones.png"}));
  const std::optional<PublishPlan> twice = PlanOf(bench);
  EXPECT_TRUE(twice && twice->pageBytes == plan->pageBytes && twice->partBytes == plan->partBytes && twice->manifestBytes == plan->manifestBytes &&
              twice->migrationBytes == plan->migrationBytes);
  nlohmann::json part = nlohmann::json::parse(plan->partBytes);
  EXPECT_TRUE(part["representations"]["2d"]["regions"]["tile.still.s.0"] == (nlohmann::json{{"page", "ficha"}, {"rect", {0, 0, 8, 10}}, {"pivot", {4, 9}}}));
  EXPECT_TRUE(part["representations"]["2d"]["regions"]["tile.still.s.1"]["rect"] == (nlohmann::json{0, 0, 8, 10}));
  nlohmann::json manifest = nlohmann::json::parse(plan->manifestBytes);
  EXPECT_TRUE(manifest["catalogVersion"] == "1.1.0" && manifest["pages"][0]["texture"] == "Tiles/1.1.0/stones.png" &&
              manifest["pages"][1] == (nlohmann::json{{"pageId", "ficha"}, {"texture", "Tiles/1.1.0/ficha.png"}, {"width", 16}, {"height", 10},
                                                      {"sha256", plan->pageSha256}}) &&
              manifest["parts"] == (nlohmann::json{"parts/stone.json", "parts/ficha.json"}) && manifest["migrations"] == (nlohmann::json{"migrations/1.0.0-1.1.0.json"}));
  EXPECT_TRUE(nlohmann::json::parse(plan->migrationBytes) ==
              (nlohmann::json{{"schemaVersion", 1}, {"catalogId", "tiles"}, {"from", "1.0.0"}, {"to", "1.1.0"}, {"parts", nlohmann::json::object()},
                              {"reasons", nlohmann::json::object()}}));
  EXPECT_FALSE(fs::exists(content / "Characters/Tiles/1.1.0")); // preparar no escribe nada
  // Una celda vacía a propósito se publica transparente aunque la hoja tenga arte en su sitio (04 §6.1): su bloque no se copia.
  ImportSheet hollow = *bench.Sheet();
  EXPECT_TRUE(hollow.SetBlank({1}, true));
  problems.clear();
  const std::optional<PublishPlan> holed = PlanPublish(root, "Plaza", TILES, hollow, problems);
  Print(problems, "plan con hueco");
  EXPECT_TRUE(holed && holed->blocks == 2 && holed->width == 32 && holed->height == 16);
  if (holed) {
    std::string reason;
    const std::optional<Bitmap> page = ReadPngBytes(holed->pageBytes, reason);
    nlohmann::json regions = nlohmann::json::parse(holed->partBytes)["representations"]["2d"]["regions"];
    EXPECT_TRUE(regions["tile.still.s.1"]["rect"] == (nlohmann::json{0, 0, 16, 16}) && regions["tile.still.s.0"]["rect"] == (nlohmann::json{17, 0, 8, 10}));
    bool clear = page.has_value();
    for (int y = 0; page && y < 16; ++y) {
      for (int x = 0; x < 16; ++x) {
        clear = clear && page->At(x, y).a == 0;
      }
    }
    EXPECT_TRUE(clear && page && page->At(17, 0) == ORANGE);
  }

  // 2. Publicar: la versión nueva entera en Content/, la anterior intacta y el descriptor con solo characterCatalog cambiado.
  const std::map<std::string, std::string> before = RootFixture::Snapshot(content);
  const std::string descriptorBefore = RootFixture::Read(descriptor);
  // Antes, un plan cuyos bytes no validan: el Character System lo rechaza fuera de Content/ y no se instala nada.
  PublishPlan broken = *plan;
  broken.partBytes = "{}\n";
  const PublishResult rejected = bench.PublishSheet(generator, broken);
  EXPECT_TRUE(!rejected.ok && !rejected.installed && !rejected.retry && Contains(rejected.message, "does not validate"));
  EXPECT_TRUE(RootFixture::Snapshot(content) == before && RootFixture::Read(descriptor) == descriptorBefore);
  std::vector<PublishStep> steps;
  // H-58: con un archivo de la versión preparada abierto un instante, como lo deja el antivirus recién escrito, la carpeta no se deja
  // mover a Content/; la instalación espera a que lo suelte en vez de fallar.
  std::thread scanner;
  const PublishResult published = bench.PublishSheet(generator, *plan, [&](PublishStep step) {
    steps.push_back(step);
    if (step == PublishStep::Staged) {
      scanner = HoldFor(PublishFolder(root, "Plaza") / "Content" / "Characters/Tiles/1.1.0/catalog.json", 150ms);
    }
  });
  if (scanner.joinable()) {
    scanner.join();
  }
  EXPECT_TRUE(published.ok && published.installed && published.message.empty());
  if (!published.ok) {
    std::fprintf(stderr, "publish: %s\n", published.message.c_str());
  }
  EXPECT_TRUE(steps == (std::vector<PublishStep>{PublishStep::Staged, PublishStep::Installed, PublishStep::Prepared}));
  EXPECT_TRUE(RootFixture::Read(content / "Characters/Tiles/1.1.0/catalog.json") == plan->manifestBytes &&
              RootFixture::Read(content / "Characters/Tiles/1.1.0/parts/ficha.json") == plan->partBytes &&
              RootFixture::Read(content / "Characters/Tiles/1.1.0/migrations/1.0.0-1.1.0.json") == plan->migrationBytes &&
              RootFixture::Read(content / "Textures/Tiles/1.1.0/ficha.png") == plan->pageBytes);
  EXPECT_TRUE(RootFixture::Read(content / "Textures/Tiles/1.1.0/stones.png") == RootFixture::Read(content / "Textures/Tiles/1.0.0/stones.png"));
  std::map<std::string, std::string> after = RootFixture::Snapshot(content);
  for (const auto &[file, bytes] : before) {
    EXPECT_TRUE(after.contains(file) && after[file] == bytes); // nada de la versión 1.0.0 cambia
  }
  EXPECT_TRUE(after.size() == before.size() + plan->created.size() + plan->copied.size());
  const std::string descriptorAfter = RootFixture::Read(descriptor);
  EXPECT_TRUE(WithoutCatalog(descriptorAfter) == WithoutCatalog(descriptorBefore));
  EXPECT_TRUE(descriptorAfter == AeProject::SetCharacterCatalogInDescriptor(descriptorBefore, plan->to));
  EXPECT_FALSE(fs::exists(PublishFolder(root, "Plaza")));
  // El juego la leería igual: el Character System la valida en Content/ y ae-project validate no ve problemas.
  CharacterProblems loading;
  const std::shared_ptr<const CharacterCatalog2D> v110 = CharacterCatalog2D::Load(content, {"tiles", "1.1.0", plan->to.manifest}, loading);
  EXPECT_TRUE(v110 && loading.empty() && v110->FindArt("ficha") != nullptr && v110->FindArt("stone") != nullptr);
  if (v110 != nullptr && v110->FindArt("ficha") != nullptr) {
    const CharacterPart2D &art = *v110->FindArt("ficha");
    EXPECT_TRUE(art.regions.size() == 2 && art.regions[0].rect == art.regions[1].rect && art.regions[0].pivot == (CharacterPoint{4, 9}));
  }
  std::vector<AeProject::Problem> validate;
  (void)AeProject::LoadProjects(generator, root, {}, AeProject::ResolveMode::Plan, validate);
  EXPECT_TRUE(validate.empty());

  // 3. La sesión abre la versión nueva al releer el descriptor; la comprobación anterior ya no vale y la pieza ya existe.
  bench.Sync(root, Games(generator, root), 2);
  EXPECT_TRUE(bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "tiles@1.1.0" && !bench.Checked());
  problems.clear();
  EXPECT_FALSE(bench.PlanSheetPublish(problems));
  EXPECT_TRUE(!problems.empty() && Contains(problems.front(), "validate the sheet first"));
  EXPECT_TRUE(bench.CheckSheet()); // desde 5C.3 la hoja edita la «ficha» publicada: el candidato la sustituye
  problems.clear();
  EXPECT_FALSE(PlanPublish(root, "Plaza", bench.Selected()->catalog, *bench.Sheet(), problems));
  EXPECT_TRUE(!problems.empty() && Contains(problems.back(), "nothing changes in the part 'ficha'")); // sin cambios no hay versión nueva

  // 4. Otro escritor cambia el menú mientras se publica. Recién instalada la versión, la edición coteja la huella del plan y no sigue;
  // entre la preparación y la sustitución, CommitDescriptorEdit lo ve bajo el bloqueo. Nada se pisa y la versión queda instalada sin
  // usarse; preparar de nuevo la reconoce, igual byte a byte, y publicar la aprovecha conservando el menú del otro.
  EXPECT_TRUE(PrepareSheet(bench, png, "ficha2"));
  plan = PlanOf(bench);
  EXPECT_TRUE(plan && plan->to.catalogVersion == "1.2.0" && !plan->resumed);
  if (!plan) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(nlohmann::json::parse(plan->manifestBytes)["migrations"] == (nlohmann::json{"migrations/1.1.0-1.2.0.json"}));
  EXPECT_TRUE(std::ranges::find(plan->copied, std::string("Characters/Tiles/1.2.0/migrations/1.0.0-1.1.0.json")) == plan->copied.end());
  const auto retitle = [&](const std::string &title) {
    AeProject::MenuEntry menu;
    menu.visible = true;
    menu.title = title;
    menu.controls = "Move: Arrows";
    const std::string bytes = AeProject::SetMenuInDescriptor(RootFixture::Read(descriptor), menu);
    RootFixture::Write(descriptor, bytes);
    return bytes;
  };
  std::string concurrent;
  const PublishResult afterInstall = bench.PublishSheet(generator, *plan, [&](PublishStep step) {
    if (step == PublishStep::Installed) {
      concurrent = retitle("Plaza nueva");
    }
  });
  EXPECT_TRUE(!afterInstall.ok && afterInstall.retry && afterInstall.installed && Contains(afterInstall.message, "changed since the publication was prepared"));
  EXPECT_TRUE(RootFixture::Read(descriptor) == concurrent && fs::exists(content / "Characters/Tiles/1.2.0/catalog.json"));
  const PublishResult stale = bench.PublishSheet(generator, *plan); // el plan tomó la huella de antes del cambio
  EXPECT_TRUE(!stale.ok && stale.retry && Contains(stale.message, "changed since the publication was prepared") && RootFixture::Read(descriptor) == concurrent);
  plan = PlanOf(bench);
  EXPECT_TRUE(plan && plan->to.catalogVersion == "1.2.0" && plan->resumed && plan->skipped.empty());
  if (!plan) {
    return TestSupport::Result();
  }
  const PublishResult beforeCommit = bench.PublishSheet(generator, *plan, [&](PublishStep step) {
    if (step == PublishStep::Prepared) {
      concurrent = retitle("Plaza nueva II");
    }
  });
  EXPECT_TRUE(!beforeCommit.ok && beforeCommit.retry && beforeCommit.installed && Contains(beforeCommit.message, "changed since the editor read it"));
  EXPECT_TRUE(RootFixture::Read(descriptor) == concurrent);
  plan = PlanOf(bench);
  EXPECT_TRUE(plan && plan->to.catalogVersion == "1.2.0" && plan->resumed);
  if (!plan) {
    return TestSupport::Result();
  }
  const PublishResult retried = bench.PublishSheet(generator, *plan);
  EXPECT_TRUE(retried.ok);
  EXPECT_TRUE(Contains(RootFixture::Read(descriptor), "\"Plaza nueva II\"") && Contains(RootFixture::Read(descriptor), "Characters/Tiles/1.2.0/catalog.json"));
  EXPECT_FALSE(fs::exists(content / "Characters/Tiles/1.2.0/migrations/1.0.0-1.1.0.json"));

  // 5. Otro escritor lleva el descriptor a otra versión antes de confirmar: no se escribe nada y el plan ya no se puede preparar.
  bench.Sync(root, Games(generator, root), 3);
  EXPECT_TRUE(PrepareSheet(bench, png, "ficha3"));
  plan = PlanOf(bench);
  EXPECT_TRUE(plan && plan->to.catalogVersion == "1.3.0");
  if (!plan) {
    return TestSupport::Result();
  }
  const std::string atV120 = RootFixture::Read(descriptor);
  RootFixture::Write(descriptor, AeProject::SetCharacterCatalogInDescriptor(atV120, TILES));
  const PublishResult moved = bench.PublishSheet(generator, *plan);
  EXPECT_TRUE(!moved.ok && moved.retry && !moved.installed && Contains(moved.message, "changed since the publication was prepared"));
  EXPECT_FALSE(fs::exists(content / "Characters/Tiles/1.3.0") || fs::exists(content / "Textures/Tiles/1.3.0"));
  problems.clear();
  EXPECT_FALSE(bench.PlanSheetPublish(problems));
  EXPECT_TRUE(!problems.empty() && Contains(problems.front(), "no longer points to tiles@1.2.0"));
  RootFixture::Write(descriptor, atV120);

  // 6. Una versión 1.3.0 distinta aparece en Content/ entre el plan y la instalación: no se toca y no se instala nada. Preparar de nuevo
  // la salta y elige 1.4.0, con el paso de migración desde la versión de partida.
  plan = PlanOf(bench);
  EXPECT_TRUE(plan && plan->to.catalogVersion == "1.3.0");
  if (!plan) {
    return TestSupport::Result();
  }
  RootFixture::Write(content / "Characters/Tiles/1.3.0/otro.json", "{}\n");
  const PublishResult taken = bench.PublishSheet(generator, *plan);
  EXPECT_TRUE(!taken.ok && taken.retry && !taken.installed && Contains(taken.message, "appeared with other contents"));
  EXPECT_TRUE(RootFixture::Read(descriptor) == atV120 && RootFixture::Read(content / "Characters/Tiles/1.3.0/otro.json") == "{}\n");
  EXPECT_FALSE(fs::exists(content / "Textures/Tiles/1.3.0"));
  plan = PlanOf(bench);
  EXPECT_TRUE(plan && plan->to.catalogVersion == "1.4.0" && plan->skipped == (std::vector<std::string>{"1.3.0"}) && !plan->resumed);
  if (!plan) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(nlohmann::json::parse(plan->migrationBytes)["from"] == "1.2.0" && nlohmann::json::parse(plan->migrationBytes)["to"] == "1.4.0");

  // 7. Sin character-2d en enable, el proyecto no valida: CharacterLab no publica ni toca enable (05 §6).
  OrderedJson noCharacters = OrderedJson::parse(atV120);
  noCharacters["enable"] = OrderedJson::array();
  RootFixture::Write(descriptor, noCharacters.dump(2) + "\n");
  const PublishResult withoutCapability = bench.PublishSheet(generator, *plan);
  EXPECT_TRUE(!withoutCapability.ok && !withoutCapability.installed && !withoutCapability.retry && Contains(withoutCapability.message, "character-2d"));
  EXPECT_TRUE(!fs::exists(content / "Characters/Tiles/1.4.0") && RootFixture::Read(descriptor) == noCharacters.dump(2) + "\n");
  RootFixture::Write(descriptor, atV120);
  const PublishResult third = bench.PublishSheet(generator, *plan);
  EXPECT_TRUE(third.ok);

  // 8. Pieza desde el lienzo (FAB-01): un dibujo pasa a la mesa como hoja y se publica por la misma puerta que una importada.
  bench.Sync(root, Games(generator, root), 4);
  EXPECT_TRUE(bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "tiles@1.4.0");
  std::string problem;
  EXPECT_FALSE(bench.SheetFromDrawing(problem)); // sin dibujo abierto
  EXPECT_TRUE(Contains(problem, "open a drawing first"));
  EXPECT_TRUE(bench.Create("Cabeza", 16, 16, problem) && bench.Document() != nullptr);
  problem.clear();
  EXPECT_FALSE(bench.SheetFromDrawing(problem)); // un lienzo transparente no tiene arte
  EXPECT_TRUE(Contains(problem, "has no visible pixel"));
  if (bench.Document() == nullptr) {
    return TestSupport::Result();
  }
  for (int y = 4; y <= 15; ++y) {
    for (int x = 5; x <= 10; ++x) {
      (void)bench.Document()->Paint(x, y, x == 5 ? GREEN : ORANGE);
    }
  }
  EXPECT_TRUE(bench.SheetFromDrawing(problem) && bench.Sheet() != nullptr && bench.SheetName() == "Cabeza");
  EXPECT_FALSE(bench.Dirty()); // el dibujo se guardó antes de pasar a la mesa
  if (bench.Sheet() == nullptr) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(bench.Sheet()->Image() == bench.Document()->Composite() && bench.Sheet()->Cells().size() == 1 &&
              bench.Sheet()->DefaultPivot() == (Point{8, 15}) && bench.Sheet()->Source() == "Cabeza.png");
  std::string reason;
  const std::optional<Bitmap> stored = ReadPngBytes(RootFixture::Read(ImportsFolder(root, "Plaza") / "Cabeza.png"), reason);
  EXPECT_TRUE(stored && *stored == bench.Document()->Composite());
  ImportSheet &sheet = *bench.Sheet();
  PartSpec spec;
  spec.id = "cabeza";
  spec.slot = "body";
  spec.family = "tiles";
  spec.rig = "tile.v1";
  spec.fragments.push_back({"tile", "tile", "base", ""});
  // La pieza propuesta ya sirve: el ID sale del nombre del dibujo, y el rig, la familia, el slot y la capa, del catálogo.
  EXPECT_TRUE(sheet.Part() == spec);
  (void)sheet.SetPart(spec);
  // Un cuadro dibujado vale para los dos de «still»: la segunda celda es la misma, añadida a mano.
  EXPECT_TRUE(sheet.AddCell({0, 0, 16, 16}, problem));
  EXPECT_TRUE(sheet.SetAction({0, 1}, "still") && sheet.SetView({0, 1}, CharacterView::S) && sheet.Number({0, 1}, 0) && bench.CheckSheet());
  Print(bench.Check().problems, "check cabeza");
  plan = PlanOf(bench);
  EXPECT_TRUE(plan && plan->to.catalogVersion == "1.5.0" && plan->blocks == 1 && plan->width == 16 && plan->height == 12);
  if (plan) {
    const PublishResult drawn = bench.PublishSheet(generator, *plan);
    EXPECT_TRUE(drawn.ok);
    CharacterProblems reloaded;
    const std::shared_ptr<const CharacterCatalog2D> v150 = CharacterCatalog2D::Load(content, {"tiles", "1.5.0", plan->to.manifest}, reloaded);
    EXPECT_TRUE(v150 && v150->FindArt("cabeza") != nullptr && v150->FindArt("ficha3") != nullptr && v150->FindArt("ficha2") != nullptr &&
                v150->FindArt("ficha") != nullptr);
    // El atlas guarda el dibujo tal cual, con su columna verde a la izquierda.
    const std::optional<Bitmap> atlas = ReadPngBytes(RootFixture::Read(content / "Textures/Tiles/1.5.0/cabeza.png"), reason);
    EXPECT_TRUE(atlas && atlas->At(0, 0) == GREEN && atlas->At(1, 0) == ORANGE && atlas->At(5, 11) == ORANGE && atlas->At(6, 0).a == 0);
  }
  EXPECT_TRUE(RootFixture::Read(content / "Characters/Tiles/1.3.0/otro.json") == "{}\n"); // la versión ajena sigue intacta
  return TestSupport::Result();
}
