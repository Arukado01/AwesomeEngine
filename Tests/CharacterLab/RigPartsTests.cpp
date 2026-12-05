// Piezas sobre el rig (5D.3, 04 §12.1 y §18): unir cada fragmento a su socket y su capa, lo que tapa, el dibujo de cada cuadro y las uniones,
// que la mesa conserva; las uniones que abre el rig en edición, y el adjunto obligatorio u opcional de un slot.
#include "CharacterLab/Appearance.h"
#include "CharacterLab/Inspection.h"
#include "CharacterLab/Publish.h"
#include "CharacterLab/RigParts.h"
#include "CharacterLab/Workbench.h"
#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Templates.h"
#include "RootFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using namespace AeCharacterLab;
  using Catalog = std::shared_ptr<const CharacterCatalog2D>;

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES; // Tests/Fixtures/Characters: A, B, Common y Halves, cada uno con la forma de Content/
  const AeProject::CharacterCatalogRef FIXTURE_A{"fixture-a", "1.0.0", "Characters/FixtureA/1.0.0/catalog.json"};

  bool Contains(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

  bool AnyContains(const std::vector<std::string> &lines, const std::string &part) {
    return std::ranges::any_of(lines, [&](const std::string &line) { return Contains(line, part); });
  }

  void Print(const std::vector<std::string> &problems, const char *where) {
    for (const std::string &problem : problems) {
      std::fprintf(stderr, "%s: %s\n", where, problem.c_str());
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

  // La sesión de la prueba: cada publicación crea una versión y el catálogo se vuelve a abrir con ella.
  struct Shop {
    Workbench &bench;
    const AeProject::Catalog &generator;
    fs::path root;
    int revision = 1;

    Catalog Reopen(const char *version) {
      bench.Sync(root, Games(generator, root), ++revision);
      Catalog catalog = bench.Catalog().catalog;
      EXPECT_TRUE(catalog && catalog->Identity() == std::string("fixture-a@") + version);
      if (!catalog || catalog->Identity() != std::string("fixture-a@") + version) {
        std::fprintf(stderr, "expected fixture-a@%s and the catalog is %s\n", version, catalog ? catalog->Identity().c_str() : "missing");
      }
      return catalog;
    }

    // La ficha de la pieza cambia como PATCH: la pieza sobre el rig no toca su contrato.
    Catalog Edit(const char *part, const PartChange &change, const char *version) {
      std::vector<std::string> problems;
      const std::optional<PublishPlan> plan = bench.PlanPartEdit(part, change, problems);
      Print(problems, version);
      EXPECT_TRUE(plan && plan->edit && plan->patch && plan->to.catalogVersion == version);
      EXPECT_TRUE(plan && bench.PublishPartEdit(generator, *plan).ok);
      return Reopen(version);
    }

    std::vector<std::string> Refused(const char *part, const PartChange &change) {
      std::vector<std::string> problems;
      EXPECT_FALSE(bench.PlanPartEdit(part, change, problems).has_value());
      return problems;
    }

    Catalog PublishRig(const char *version, bool patch) {
      std::vector<std::string> problems;
      EXPECT_TRUE(bench.CheckRig());
      Print(bench.RigChecked().problems, "check");
      const std::optional<PublishPlan> plan = bench.PlanRigPublish(problems);
      Print(problems, version);
      EXPECT_TRUE(plan && plan->patch == patch && plan->to.catalogVersion == version);
      EXPECT_TRUE(plan && bench.PublishRig(generator, *plan).ok);
      return Reopen(version);
    }
  };

  const CharacterFragment2D *FragmentOf(const CharacterPart2D &art, const char *fragment) {
    const auto found = std::ranges::find_if(art.fragments, [&](const CharacterFragment2D &candidate) { return candidate.id == fragment; });
    return found != art.fragments.end() ? &*found : nullptr;
  }

  // La región que dibuja un fragmento en un cuadro; nullptr si no tiene esa pose.
  const CharacterRegion2D *RegionOf(const CharacterPart2D &art, const char *fragment, const char *action, CharacterView view, std::size_t frame) {
    const CharacterFragment2D *found = FragmentOf(art, fragment);
    const std::vector<std::size_t> *frames = found != nullptr ? found->Frames(action, view) : nullptr;
    return frames != nullptr && frame < frames->size() && (*frames)[frame] < art.regions.size() ? &art.regions[(*frames)[frame]] : nullptr;
  }

  // La unión de una región con un socket, medida desde su pivote: lo que el rig comprueba y lo que la mesa conserva.
  std::optional<CharacterPoint> Reach(const CharacterRegion2D *region, const char *socket) {
    if (region == nullptr) {
      return std::nullopt;
    }
    for (const auto &[name, point] : region->ends) {
      if (name == socket) {
        return CharacterPoint{point.x - region->pivot.x, point.y - region->pivot.y};
      }
    }
    return std::nullopt;
  }

  EndChange End(const char *region, const char *socket, int x, int y) {
    EndChange end;
    end.region = region;
    end.socket = socket;
    end.point = CharacterPoint{x, y};
    return end;
  }

  PoseChange Pose(const char *fragment, const char *action, CharacterView view, std::vector<std::string> regions) {
    PoseChange pose;
    pose.fragment = fragment;
    pose.action = action;
    pose.view = view;
    pose.regions = std::move(regions);
    return pose;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  // Una raíz con Feria, que declara fixture-a@1.0.0 con Common: el settler lleva la linterna en la mano derecha sobre el rig small.v1.
  const TestSupport::TempWorkspace workspace("ae_characterlab_rigparts");
  const fs::path root = workspace.Root() / "Taller";
  const fs::path content = root / "Content";
  const AeProject::Catalog generator = AeProject::LoadCatalog(RootFixture::CATALOG);
  EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", "Feria", "--profile", "minimal@1", "--enable", "character-2d"}) == 0);
  for (const char *part : {"A", "Common"}) {
    fs::copy(FIXTURES / part, content, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
  }
  const fs::path feria = root / AeProject::Text::PathFromUtf8(AeProject::DescriptorPath("Feria"));
  RootFixture::Write(feria, AeProject::SetCharacterCatalogInDescriptor(RootFixture::Read(feria), FIXTURE_A));

  Workbench bench;
  bench.Sync(root, Games(generator, root), 1);
  EXPECT_TRUE(bench.Select("Feria") && bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "fixture-a@1.0.0");
  Catalog catalog = bench.Catalog().catalog;
  if (!catalog) {
    return TestSupport::Result();
  }
  Shop shop{bench, generator, root};
  std::string problem;
  std::vector<std::string> problems;

  // 1. Qué dibuja sobre cada rig: las piezas que admiten las definiciones que lo usan, y el socket y la capa de cada fragmento.
  EXPECT_TRUE(PartsOn(*catalog, "small.v1") == (std::vector<std::string>{"linen01", "face01", "short02", "common:hat01", "lantern01"}));
  EXPECT_TRUE(PartsOn(*catalog, "small8.v1") == (std::vector<std::string>{"linen01", "face01", "short02"}) && PartsOn(*catalog, "nobody.v1").empty());
  const std::vector<RigFragment> fragments = FragmentsOn(*catalog, "small.v1");
  EXPECT_TRUE(fragments.size() == 5 && fragments.back() == (RigFragment{"lantern01", "lantern", "hand.right", "tool.right"}));

  // 2. Un hueso que se alarga en un cuadro: la mano derecha, cuatro píxeles más lejos del cuerpo en walk S, cuadro 1. El rig vale y se publica.
  EXPECT_TRUE(bench.EditRig("small.v1", problem) && bench.Rig() != nullptr);
  if (bench.Rig() == nullptr) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(bench.Rig()->MoveSocket("walk", CharacterView::S, 1, "hand.right", CharacterPoint{13, 41}, false));
  catalog = shop.PublishRig("1.0.2", true); // la 1.0.1 ya es de los catálogos de prueba
  if (!catalog || catalog->FindRig("small.v1") == nullptr) {
    return TestSupport::Result();
  }
  // Con un solo dibujo de frente, la linterna no llega al cuerpo en todos los cuadros: lo dice con sus dos cuadros y no une nada a medias.
  problems.clear();
  EXPECT_TRUE(UnionEnds(*catalog, *catalog->FindRig("small.v1"), "lantern01", "lantern", "body", problems).empty());
  EXPECT_TRUE(AnyContains(problems, "the drawing 'lantern.s' of fragment 'lantern' cannot reach the socket 'body' in every frame: it is 4 px further in action 'walk', view S, frame 1"));
  Print(problems, "un solo dibujo");
  problems.clear();
  EXPECT_TRUE(UnionEnds(*catalog, *catalog->FindRig("small.v1"), "lantern01", "lantern", "hand.right", problems).empty() && AnyContains(problems, "already sits on the socket"));
  problems.clear();
  EXPECT_TRUE(UnionEnds(*catalog, *catalog->FindRig("small.v1"), "lantern01", "lantern", "tail", problems).empty() && AnyContains(problems, "has no socket 'tail'"));

  // 3. Un dibujo por cuadro (04 §18): ese cuadro usa otro dibujo de la pieza en vez de estirar el mismo. Es PATCH.
  {
    PartChange change;
    change.poses.push_back(Pose("lantern", "walk", CharacterView::S, {"lantern.s", "lantern.w", "lantern.s", "lantern.s", "lantern.s", "lantern.s", "lantern.s", "lantern.s"}));
    catalog = shop.Edit("lantern01", change, "1.0.3");
  }
  const CharacterPart2D *art = catalog ? catalog->FindArt("lantern01") : nullptr;
  EXPECT_TRUE(art != nullptr && RegionOf(*art, "lantern", "walk", CharacterView::S, 1) != nullptr && RegionOf(*art, "lantern", "walk", CharacterView::S, 1)->id == "lantern.w" &&
              RegionOf(*art, "lantern", "walk", CharacterView::S, 2)->id == "lantern.s");
  if (art == nullptr) {
    return TestSupport::Result();
  }
  // Lo que no vale: una región que la pieza no tiene, y un cuadro de menos, que rechaza el Character System.
  {
    PartChange change;
    change.poses.push_back(Pose("lantern", "walk", CharacterView::S, {"lantern.x"}));
    EXPECT_TRUE(AnyContains(shop.Refused("lantern01", change), "has no region 'lantern.x'"));
    change.poses = {Pose("lantern", "walk", CharacterView::S, {"lantern.s", "lantern.s", "lantern.s"})};
    EXPECT_TRUE(AnyContains(shop.Refused("lantern01", change), "frame-count-mismatch"));
    change.poses = {Pose("farol", "walk", CharacterView::S, {"lantern.s"})};
    EXPECT_TRUE(AnyContains(shop.Refused("lantern01", change), "has no fragment 'farol'"));
  }

  // 4. Uniones: con su dibujo propio en ese cuadro, cada dibujo de la linterna llega al cuerpo; el punto se mide en todos los cuadros.
  problems.clear();
  const std::vector<EndChange> ends = UnionEnds(*catalog, *catalog->FindRig("small.v1"), "lantern01", "lantern", "body", problems);
  Print(problems, "uniones");
  // En el orden de las regiones del catálogo, que es el de sus IDs.
  EXPECT_TRUE(ends == (std::vector<EndChange>{End("lantern.e", "body", -4, 5), End("lantern.n", "body", -4, 2), End("lantern.s", "body", 10, 2), End("lantern.w", "body", 14, 2)}));
  {
    PartChange change;
    change.ends = ends;
    catalog = shop.Edit("lantern01", change, "1.0.4");
  }
  art = catalog ? catalog->FindArt("lantern01") : nullptr;
  if (art == nullptr) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(Reach(RegionOf(*art, "lantern", "idle", CharacterView::S, 0), "body") == std::optional<CharacterPoint>(CharacterPoint{7, 0}) &&
              Reach(RegionOf(*art, "lantern", "walk", CharacterView::S, 1), "body") == std::optional<CharacterPoint>(CharacterPoint{11, 0}) &&
              Reach(RegionOf(*art, "lantern", "death", CharacterView::E, 2), "body") == std::optional<CharacterPoint>(CharacterPoint{-7, 3}));
  // Una unión que no se sostiene no se publica: el Character System dice el cuadro.
  {
    PartChange change;
    change.ends.push_back(End("lantern.e", "body", 0, 5));
    const std::vector<std::string> refused = shop.Refused("lantern01", change);
    EXPECT_TRUE(AnyContains(refused, "open-union") && AnyContains(refused, "ends 4 px from the socket 'body'"));
    change.ends = {End("lantern.q", "body", 0, 0)};
    EXPECT_TRUE(AnyContains(shop.Refused("lantern01", change), "has no region 'lantern.q'"));
    change.ends = {End("lantern.e", "Body", 0, 0)};
    EXPECT_TRUE(AnyContains(shop.Refused("lantern01", change), "is not a valid socket ID"));
  }

  // 5. El rig en edición: alejar la mano tres píxeles en idle E, cuadro 0, abre la unión, y se ve antes de validar con su cuadro y su
  // distancia, como lo dirá el Character System; a un píxel, cierra.
  EXPECT_TRUE(OpenUnions(bench.Rig()->Rig(), *catalog).empty());
  EXPECT_TRUE(bench.Rig()->MoveSocket("idle", CharacterView::E, 0, "hand.right", CharacterPoint{34, 37}, false));
  const std::vector<OpenUnion> open = OpenUnions(bench.Rig()->Rig(), *catalog);
  EXPECT_TRUE(open.size() == 1);
  if (open.size() == 1) {
    const OpenUnion &found = open.front();
    EXPECT_TRUE(found.part == "lantern01" && found.fragment == "lantern" && found.region == "lantern.e" && found.action == "idle" && found.view == CharacterView::E &&
                found.frame == 0 && found.socket == "body" && found.end == (CharacterPoint{27, 40}) && found.target == (CharacterPoint{24, 40}) && found.gap == 3);
  }
  EXPECT_FALSE(bench.CheckRig());
  EXPECT_TRUE(AnyContains(bench.RigChecked().problems, "open-union") &&
              AnyContains(bench.RigChecked().problems, "in action 'idle', view E, frame 0, the region 'lantern.e' of fragment 'lantern' ends 3 px from the socket 'body'"));
  problems.clear();
  EXPECT_FALSE(bench.PlanRigPublish(problems).has_value());
  EXPECT_TRUE(bench.Rig()->Undo() && bench.Rig()->MoveSocket("idle", CharacterView::E, 0, "hand.right", CharacterPoint{32, 37}, false));
  EXPECT_TRUE(OpenUnions(bench.Rig()->Rig(), *catalog).empty() && bench.CheckRig());
  EXPECT_TRUE(bench.Rig()->Undo());

  // 6. El arte vuelve a la mesa (5C.3) y la pieza se rehace desde la hoja: cada cuadro conserva su unión, a la misma distancia de su pivote.
  EXPECT_TRUE(bench.SheetFromPart("lantern01", problem) && bench.Sheet() != nullptr);
  if (!problem.empty()) {
    std::fprintf(stderr, "mesa: %s\n", problem.c_str());
  }
  // En la mesa, el pivote del cuadro 1 de idle S se corre un píxel: su unión se corre con él.
  if (bench.Sheet() != nullptr) {
    const std::vector<ImportCell> &cells = bench.Sheet()->Cells();
    const auto moved = std::ranges::find_if(cells, [](const ImportCell &cell) { return cell.label.action == "idle" && cell.label.view == CharacterView::S && cell.label.frame == 1; });
    EXPECT_TRUE(moved != cells.end() && moved->pivot.has_value());
    if (moved != cells.end() && moved->pivot) {
      const std::size_t index = static_cast<std::size_t>(moved - cells.begin());
      const Point pivot{moved->pivot->x + 1, moved->pivot->y};
      EXPECT_TRUE(bench.Sheet()->SetPivot({index}, pivot));
    }
  }
  EXPECT_TRUE(bench.CheckSheet());
  Print(bench.Check().problems, "mesa");
  problems.clear();
  const std::optional<PublishPlan> remade = bench.PlanSheetPublish(problems);
  Print(problems, "mesa, plan");
  EXPECT_TRUE(remade && remade->edit && remade->to.catalogVersion == "1.0.5");
  EXPECT_TRUE(remade && bench.PublishSheet(generator, *remade).ok);
  catalog = shop.Reopen("1.0.5");
  art = catalog ? catalog->FindArt("lantern01") : nullptr;
  if (art == nullptr) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(RegionOf(*art, "lantern", "idle", CharacterView::S, 0) != nullptr && RegionOf(*art, "lantern", "idle", CharacterView::S, 0)->id != "lantern.s");
  EXPECT_TRUE(Reach(RegionOf(*art, "lantern", "idle", CharacterView::S, 1), "body") == std::optional<CharacterPoint>(CharacterPoint{7, 0}) &&
              Reach(RegionOf(*art, "lantern", "walk", CharacterView::S, 1), "body") == std::optional<CharacterPoint>(CharacterPoint{11, 0}) &&
              Reach(RegionOf(*art, "lantern", "walk", CharacterView::S, 2), "body") == std::optional<CharacterPoint>(CharacterPoint{7, 0}) &&
              Reach(RegionOf(*art, "lantern", "attack", CharacterView::E, 3), "body") == std::optional<CharacterPoint>(CharacterPoint{-7, 3}) &&
              Reach(RegionOf(*art, "lantern", "death", CharacterView::N, 2), "body") == std::optional<CharacterPoint>(CharacterPoint{-7, 0}));
  EXPECT_TRUE(OpenUnions(bench.Rig()->Rig(), *catalog).empty());

  // 7. Un socket de respaldo (04 §12.1): «back» nace en el rig como MINOR, y la linterna pasa a él sin tocar el rig. Con sus uniones al
  // cuerpo medidas desde la mano no puede: el Character System lo dice. Sin ellas, es PATCH.
  EXPECT_TRUE(bench.Rig()->AddSocket("back", "body", problem));
  catalog = shop.PublishRig("1.1.0", false);
  {
    PartChange change;
    change.fragmentSockets["lantern"] = "back";
    EXPECT_TRUE(AnyContains(shop.Refused("lantern01", change), "open-union"));
    change.ends = DropUnion(*catalog, "lantern01", "lantern", "body");
    EXPECT_TRUE(!change.ends.empty() && std::ranges::none_of(change.ends, [](const EndChange &end) { return end.point.has_value() || end.socket != "body"; }));
    catalog = shop.Edit("lantern01", change, "1.1.1");
  }
  art = catalog ? catalog->FindArt("lantern01") : nullptr;
  if (art == nullptr || FragmentOf(*art, "lantern") == nullptr) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(FragmentOf(*art, "lantern")->socket == "back" && std::ranges::all_of(art->regions, [](const CharacterRegion2D &region) { return region.ends.empty(); }));
  EXPECT_TRUE(DropUnion(*catalog, "lantern01", "lantern", "body").empty());
  {
    // El compositor del motor la dibuja con su pivote en el socket nuevo.
    AnimationManager animations;
    CharacterSprite2D actor(catalog, "settler", animations, 1);
    CharacterProblems applying;
    std::optional<AppearanceDraft> draft = AppearanceDraft::Start(catalog, "settler", applying);
    EXPECT_TRUE(draft.has_value());
    if (draft) {
      draft->SetPart("tool.right", "lantern01");
      EXPECT_TRUE(draft->Apply(applying) && actor.ApplyAppearance(draft->Applied(), applying) && actor.SetAction("idle"));
      actor.SetView(CharacterView::S);
      const Inspection seen = Inspect(actor, *catalog->FindRig("small.v1"), sf::Vector2f(200.f, 150.f));
      const auto back = std::ranges::find_if(seen.sockets, [](const SocketSpot &spot) { return spot.socket == "back"; });
      const auto lantern = std::ranges::find_if(seen.fragments, [](const FragmentSpot &spot) { return spot.fragment == "lantern"; });
      const CharacterRegion2D *region = RegionOf(*art, "lantern", "idle", CharacterView::S, 0);
      EXPECT_TRUE(back != seen.sockets.end() && lantern != seen.fragments.end() && region != nullptr);
      if (back != seen.sockets.end() && lantern != seen.fragments.end() && region != nullptr) {
        EXPECT_TRUE(back->position == sf::Vector2f(200.f, 124.f)); // pies (200,150) + socket (24,32) − raíz (24,58)
        EXPECT_TRUE(lantern->corner == sf::Vector2f(back->position.x - static_cast<float>(region->pivot.x), back->position.y - static_cast<float>(region->pivot.y)));
      }
    }
  }
  // Lo que el rig no tiene no se une: un socket o una capa inventados los rechaza la validación; un ID mal escrito, antes.
  {
    PartChange change;
    change.fragmentSockets["lantern"] = "tail";
    const std::vector<std::string> refused = shop.Refused("lantern01", change);
    EXPECT_TRUE(AnyContains(refused, "incompatible-rig") && AnyContains(refused, "has no such socket"));
    change.fragmentSockets["lantern"] = "Back";
    EXPECT_TRUE(AnyContains(shop.Refused("lantern01", change), "'Back' is not a valid socket ID"));
    change.fragmentSockets.clear();
    change.fragmentLayers["lantern"] = "cape";
    EXPECT_TRUE(AnyContains(shop.Refused("lantern01", change), "has no such layer"));
    change.fragmentLayers.clear();
    change.fragmentSockets["farol"] = "back";
    EXPECT_TRUE(AnyContains(shop.Refused("lantern01", change), "has no fragment 'farol'"));
  }

  // 8. Su capa y lo que tapa (04 §12.1): la linterna pasa a la capa de la cabeza y tapa el pelo mientras se lleva.
  {
    PartChange change;
    change.fragmentLayers["lantern"] = "head.top";
    change.hides = std::vector<std::string>{"hair"};
    catalog = shop.Edit("lantern01", change, "1.1.2");
  }
  art = catalog ? catalog->FindArt("lantern01") : nullptr;
  EXPECT_TRUE(art != nullptr && FragmentOf(*art, "lantern") != nullptr && FragmentOf(*art, "lantern")->layer == "head.top" && art->hides == (std::vector<std::string>{"hair"}));
  {
    PartChange change;
    change.hides = std::vector<std::string>{"hair", "hair"};
    EXPECT_TRUE(AnyContains(shop.Refused("lantern01", change), "would hide the layer 'hair' twice"));
    change.hides = std::vector<std::string>{"cape"};
    EXPECT_TRUE(AnyContains(shop.Refused("lantern01", change), "has no such layer"));
    change.hides = std::vector<std::string>{"hair"};
    EXPECT_TRUE(AnyContains(shop.Refused("lantern01", change), "nothing changes in the part 'lantern01'"));
  }

  // 9. Una vista más con dibujos que la pieza ya tiene, y una vista que el rig dibuja no se puede dejar sin dibujo.
  {
    const CharacterRegion2D *drawn = art != nullptr ? RegionOf(*art, "lantern", "idle", CharacterView::E, 0) : nullptr;
    EXPECT_TRUE(drawn != nullptr);
    if (drawn != nullptr) {
      const std::string east = drawn->id; // el catálogo se vuelve a abrir con cada versión: el ID se guarda aparte
      PartChange change;
      change.poses.push_back(Pose("lantern", "idle", CharacterView::NE, {east, east}));
      catalog = shop.Edit("lantern01", change, "1.1.3");
      art = catalog ? catalog->FindArt("lantern01") : nullptr;
      EXPECT_TRUE(art != nullptr && RegionOf(*art, "lantern", "idle", CharacterView::NE, 1) != nullptr && RegionOf(*art, "lantern", "idle", CharacterView::NE, 1)->id == east);
      // Quitarla la deja como estaba.
      change.poses = {Pose("lantern", "idle", CharacterView::NE, {})};
      catalog = shop.Edit("lantern01", change, "1.1.4");
      art = catalog ? catalog->FindArt("lantern01") : nullptr;
      EXPECT_TRUE(art != nullptr && RegionOf(*art, "lantern", "idle", CharacterView::NE, 0) == nullptr);
      change.poses = {Pose("lantern", "idle", CharacterView::N, {})};
      const std::vector<std::string> refused = shop.Refused("lantern01", change);
      EXPECT_TRUE(AnyContains(refused, "does not validate") && AnyContains(refused, "missing-coverage"));
    }
  }

  // 10. Adjunto obligatorio u opcional (04 §12.1): el torso del settler pasa a opcional como MINOR y pierde su reserva; al revés es MAJOR.
  {
    SlotChange optional;
    optional.slot = "torso";
    optional.accepts = {"linen01"};
    optional.fallback = "linen01";
    optional.required = false;
    problems.clear();
    const std::optional<PublishPlan> plan = bench.PlanDefinitionPublish("settler", {optional}, problems);
    Print(problems, "opcional");
    EXPECT_TRUE(plan && !plan->patch && plan->to.catalogVersion == "1.2.0" && bench.PublishDefinition(generator, *plan).ok);
    catalog = shop.Reopen("1.2.0");
    const CharacterDefinition *settler = catalog ? catalog->Model().FindDefinition("settler") : nullptr;
    const CharacterSlot *torso = settler != nullptr ? settler->FindSlot("torso") : nullptr;
    EXPECT_TRUE(torso != nullptr && !torso->required && torso->fallback.empty() && torso->accepts == (std::vector<std::string>{"linen01"}));
    SlotChange required;
    required.slot = "face";
    required.accepts = {"face01"};
    required.required = true;
    problems.clear();
    EXPECT_FALSE(bench.PlanDefinitionPublish("settler", {required}, problems).has_value());
    EXPECT_TRUE(AnyContains(problems, "making it required is a MAJOR change"));
    // Decir lo que ya es no cambia nada.
    required.required = false;
    problems.clear();
    EXPECT_FALSE(bench.PlanDefinitionPublish("settler", {required}, problems).has_value());
    EXPECT_TRUE(AnyContains(problems, "nothing changes in the definition 'settler'"));
  }
  return TestSupport::Result();
}
