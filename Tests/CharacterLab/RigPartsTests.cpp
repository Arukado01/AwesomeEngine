// Piezas sobre el rig con sockets, capas y uniones.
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

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES; // fixtures A, B, Common y Halves con forma de Content/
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

  // Sesión que reabre el catálogo tras cada publicación.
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

    // Editar la pieza sobre el rig es PATCH.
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

  // Región de un fragmento en un cuadro, o nullptr.
  const CharacterRegion2D *RegionOf(const CharacterPart2D &art, const char *fragment, const char *action, CharacterView view, std::size_t frame) {
    const CharacterFragment2D *found = FragmentOf(art, fragment);
    const std::vector<std::size_t> *frames = found != nullptr ? found->Frames(action, view) : nullptr;
    return frames != nullptr && frame < frames->size() && (*frames)[frame] < art.regions.size() ? &art.regions[(*frames)[frame]] : nullptr;
  }

  // Unión de una región con un socket desde su pivote.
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
  // Raíz con Feria y el settler con linterna.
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

  // Piezas, sockets y capas sobre cada rig.
  EXPECT_TRUE(PartsOn(*catalog, "small.v1") == (std::vector<std::string>{"linen01", "face01", "short02", "common:hat01", "lantern01"}));
  EXPECT_TRUE(PartsOn(*catalog, "small8.v1") == (std::vector<std::string>{"linen01", "face01", "short02"}) && PartsOn(*catalog, "nobody.v1").empty());
  const std::vector<RigFragment> fragments = FragmentsOn(*catalog, "small.v1");
  EXPECT_TRUE(fragments.size() == 5 && fragments.back() == (RigFragment{"lantern01", "lantern", "hand.right", "tool.right"}));

  // Un hueso alargado en un cuadro sigue valiendo.
  EXPECT_TRUE(bench.EditRig("small.v1", problem) && bench.Rig() != nullptr);
  if (bench.Rig() == nullptr) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(bench.Rig()->MoveSocket("walk", CharacterView::S, 1, "hand.right", CharacterPoint{13, 41}, false));
  catalog = shop.PublishRig("1.0.2", true); // la 1.0.1 ya es de los catálogos de prueba
  if (!catalog || catalog->FindRig("small.v1") == nullptr) {
    return TestSupport::Result();
  }
  // Con un solo dibujo la unión falla en dos cuadros.
  problems.clear();
  EXPECT_TRUE(UnionEnds(*catalog, *catalog->FindRig("small.v1"), "lantern01", "lantern", "body", problems).empty());
  EXPECT_TRUE(AnyContains(problems, "the drawing 'lantern.s' of fragment 'lantern' cannot reach the socket 'body' in every frame: it is 4 px further in action 'walk', view S, frame 1"));
  Print(problems, "un solo dibujo");
  problems.clear();
  EXPECT_TRUE(UnionEnds(*catalog, *catalog->FindRig("small.v1"), "lantern01", "lantern", "hand.right", problems).empty() && AnyContains(problems, "already sits on the socket"));
  problems.clear();
  EXPECT_TRUE(UnionEnds(*catalog, *catalog->FindRig("small.v1"), "lantern01", "lantern", "tail", problems).empty() && AnyContains(problems, "has no socket 'tail'"));

  // Otro dibujo en un cuadro es PATCH.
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
  // Rechaza regiones ajenas y cuadros de menos.
  {
    PartChange change;
    change.poses.push_back(Pose("lantern", "walk", CharacterView::S, {"lantern.x"}));
    EXPECT_TRUE(AnyContains(shop.Refused("lantern01", change), "has no region 'lantern.x'"));
    change.poses = {Pose("lantern", "walk", CharacterView::S, {"lantern.s", "lantern.s", "lantern.s"})};
    EXPECT_TRUE(AnyContains(shop.Refused("lantern01", change), "frame-count-mismatch"));
    change.poses = {Pose("farol", "walk", CharacterView::S, {"lantern.s"})};
    EXPECT_TRUE(AnyContains(shop.Refused("lantern01", change), "has no fragment 'farol'"));
  }

  // Cada dibujo de la linterna llega al cuerpo.
  problems.clear();
  const std::vector<EndChange> ends = UnionEnds(*catalog, *catalog->FindRig("small.v1"), "lantern01", "lantern", "body", problems);
  Print(problems, "uniones");
  // En el orden de las regiones, por ID.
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
  // Una unión rota no se publica.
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

  // Alejar la mano abre la unión antes de validar.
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

  // Rehacer la pieza desde la hoja conserva las uniones.
  EXPECT_TRUE(bench.SheetFromPart("lantern01", problem) && bench.Sheet() != nullptr);
  if (!problem.empty()) {
    std::fprintf(stderr, "mesa: %s\n", problem.c_str());
  }
  // Mover el pivote en la mesa mueve su unión.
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

  // La linterna pasa al socket «back» sin tocar el rig.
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
    // El motor la dibuja con el pivote en el socket nuevo.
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
  // No se une a sockets ni capas inexistentes.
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

  // La linterna cambia de capa y tapa el pelo.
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

  // Añade una vista y exige dibujo en las del rig.
  {
    const CharacterRegion2D *drawn = art != nullptr ? RegionOf(*art, "lantern", "idle", CharacterView::E, 0) : nullptr;
    EXPECT_TRUE(drawn != nullptr);
    if (drawn != nullptr) {
      const std::string east = drawn->id; // el ID se guarda porque el catálogo se reabre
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

  // Pasar un slot a opcional es MINOR, al revés MAJOR.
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
